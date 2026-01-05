/*
 * func_tracer.cc - GCC Function Tracer Plugin
 *
 * 在函数入口/出口插入调试语句，打印函数名到 stderr
 * 编译期通过可替换的决策库决定追踪哪些函数
 */

/* GCC 插件头文件 - 顺序很重要！ */
#include "gcc-plugin.h"
#include "plugin-version.h"
#include "config.h"
#include "system.h"
#include "coretypes.h"
#include "tree.h"
#include "tree-pass.h"
#include "cgraph.h"
#include "plugin.h"
#include "diagnostic.h"
#include "langhooks.h"
#include "context.h"
#include "gimple.h"
#include "stringpool.h"
#include "gimple-iterator.h"
#include "tree-cfg.h"
#include "basic-block.h"
#include "attribs.h"
#include "gimplify.h"

/* 标准库 */
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <dlfcn.h>

/* 必须声明 GPL 兼容 */
int plugin_is_GPL_compatible;

/* 决策函数类型 */
typedef int (*filter_func_t)(const char*, const char*, int);

/* 全局状态 */
static void* filter_handle = nullptr;
static filter_func_t should_instrument_func = nullptr;

/* 缓存的声明 */
static tree cached_depth_var = NULL_TREE;
static tree cached_fprintf_decl = NULL_TREE;
static tree cached_stderr_decl = NULL_TREE;

/* 插件参数 */
static const char* filter_library_path = nullptr;

/*
 * 加载决策库
 */
static bool load_filter_library(const char* path)
{
    if (!path)
        return true;

    filter_handle = dlopen(path, RTLD_NOW);
    if (!filter_handle) {
        error("cannot load filter library %qs: %s", path, dlerror());
        return false;
    }

    should_instrument_func = (filter_func_t)dlsym(filter_handle,
                                                   "trace_should_instrument");
    if (!should_instrument_func) {
        error("filter library missing %<trace_should_instrument%>");
        dlclose(filter_handle);
        filter_handle = nullptr;
        return false;
    }

    return true;
}

/*
 * 默认决策逻辑
 */
static bool default_should_instrument(tree fndecl)
{
    if (DECL_ARTIFICIAL(fndecl))
        return false;

    if (!DECL_NAME(fndecl))
        return false;

    const char* name = IDENTIFIER_POINTER(DECL_NAME(fndecl));
    if (!name)
        return false;

    if (name[0] == '_' && name[1] == '_')
        return false;

    return true;
}

/*
 * 检查是否应该插桩此函数
 */
static bool check_should_instrument(tree fndecl)
{
    if (!fndecl || !DECL_NAME(fndecl))
        return false;

    if (should_instrument_func) {
        const char* func_name = lang_hooks.decl_printable_name(fndecl, 2);
        const char* file_name = DECL_SOURCE_FILE(fndecl);
        int line = DECL_SOURCE_LINE(fndecl);

        return should_instrument_func(func_name,
                                      file_name ? file_name : "",
                                      line) != 0;
    }

    return default_should_instrument(fndecl);
}

/*
 * 获取或创建全局深度变量
 */
static tree get_depth_variable()
{
    if (cached_depth_var != NULL_TREE)
        return cached_depth_var;

    tree id = get_identifier("__trace_depth");
    cached_depth_var = build_decl(UNKNOWN_LOCATION, VAR_DECL,
                                   id, integer_type_node);

    TREE_STATIC(cached_depth_var) = 1;
    TREE_PUBLIC(cached_depth_var) = 0;
    DECL_ARTIFICIAL(cached_depth_var) = 1;
    TREE_USED(cached_depth_var) = 1;
    DECL_CONTEXT(cached_depth_var) = NULL_TREE;
    set_decl_tls_model(cached_depth_var, TLS_MODEL_LOCAL_EXEC);
    DECL_INITIAL(cached_depth_var) = integer_zero_node;

    varpool_node::finalize_decl(cached_depth_var);

    return cached_depth_var;
}

/*
 * 获取 fprintf 函数声明
 */
static tree get_fprintf_decl()
{
    if (cached_fprintf_decl != NULL_TREE)
        return cached_fprintf_decl;

    cached_fprintf_decl = builtin_decl_explicit(BUILT_IN_FPRINTF);
    return cached_fprintf_decl;
}

/*
 * 获取 stderr 声明
 * macOS: __stderrp, Linux: stderr
 */
static tree get_stderr_decl()
{
    if (cached_stderr_decl != NULL_TREE)
        return cached_stderr_decl;

#ifdef __APPLE__
    tree id = get_identifier("__stderrp");
#else
    tree id = get_identifier("stderr");
#endif
    tree file_ptr_type = build_pointer_type(void_type_node);

    cached_stderr_decl = build_decl(UNKNOWN_LOCATION, VAR_DECL, id, file_ptr_type);
    TREE_PUBLIC(cached_stderr_decl) = 1;
    DECL_EXTERNAL(cached_stderr_decl) = 1;
    TREE_STATIC(cached_stderr_decl) = 1;

    return cached_stderr_decl;
}

/*
 * 构建字符串常量的指针
 */
static tree build_string_ptr(const char* str)
{
    size_t len = strlen(str) + 1;
    tree str_tree = build_string(len, str);
    tree str_type = build_array_type_nelts(char_type_node, len);
    TREE_TYPE(str_tree) = str_type;

    /* 创建地址表达式 */
    tree ptr = build1(ADDR_EXPR,
                      build_pointer_type(TREE_TYPE(TREE_TYPE(str_tree))),
                      str_tree);
    TREE_CONSTANT(ptr) = 1;

    return ptr;
}

/*
 * 在函数入口插入追踪代码
 */
static void insert_enter_trace(gimple_seq* seq, const char* func_name)
{
    tree fprintf_fn = get_fprintf_decl();
    tree stderr_var = get_stderr_decl();
    tree depth_var = get_depth_variable();

    if (!fprintf_fn) {
        warning(0, "cannot find fprintf builtin");
        return;
    }

    /* 1. fprintf(stderr, "%*s", depth * 2, "") - 打印缩进 */
    {
        tree format = build_string_ptr("%*s");
        tree empty = build_string_ptr("");

        /* 创建临时变量存储 depth * 2 */
        tree width_tmp = create_tmp_var(integer_type_node, "width");
        tree two = build_int_cst(integer_type_node, 2);

        gassign* mult = gimple_build_assign(width_tmp, MULT_EXPR, depth_var, two);
        gimple_seq_add_stmt(seq, mult);

        gcall* call = gimple_build_call(fprintf_fn, 4,
                                         stderr_var, format, width_tmp, empty);
        gimple_seq_add_stmt(seq, call);
    }

    /* 2. fprintf(stderr, "enter %s\n", func_name) */
    {
        tree format = build_string_ptr("enter %s\n");
        tree name = build_string_ptr(func_name);

        gcall* call = gimple_build_call(fprintf_fn, 3,
                                         stderr_var, format, name);
        gimple_seq_add_stmt(seq, call);
    }

    /* 3. __trace_depth++ */
    {
        tree one = build_int_cst(integer_type_node, 1);
        tree tmp = create_tmp_var(integer_type_node, "depth_tmp");

        gassign* load = gimple_build_assign(tmp, depth_var);
        gimple_seq_add_stmt(seq, load);

        gassign* inc = gimple_build_assign(tmp, PLUS_EXPR, tmp, one);
        gimple_seq_add_stmt(seq, inc);

        gassign* store = gimple_build_assign(depth_var, tmp);
        gimple_seq_add_stmt(seq, store);
    }
}

/*
 * 在函数出口插入追踪代码
 */
static void insert_leave_trace(gimple_seq* seq, const char* func_name)
{
    tree fprintf_fn = get_fprintf_decl();
    tree stderr_var = get_stderr_decl();
    tree depth_var = get_depth_variable();

    if (!fprintf_fn)
        return;

    /* 1. __trace_depth-- */
    {
        tree one = build_int_cst(integer_type_node, 1);
        tree tmp = create_tmp_var(integer_type_node, "depth_tmp");

        gassign* load = gimple_build_assign(tmp, depth_var);
        gimple_seq_add_stmt(seq, load);

        gassign* dec = gimple_build_assign(tmp, MINUS_EXPR, tmp, one);
        gimple_seq_add_stmt(seq, dec);

        gassign* store = gimple_build_assign(depth_var, tmp);
        gimple_seq_add_stmt(seq, store);
    }

    /* 2. fprintf(stderr, "%*s", depth * 2, "") */
    {
        tree format = build_string_ptr("%*s");
        tree empty = build_string_ptr("");
        tree width_tmp = create_tmp_var(integer_type_node, "width");
        tree two = build_int_cst(integer_type_node, 2);

        gassign* mult = gimple_build_assign(width_tmp, MULT_EXPR, depth_var, two);
        gimple_seq_add_stmt(seq, mult);

        gcall* call = gimple_build_call(fprintf_fn, 4,
                                         stderr_var, format, width_tmp, empty);
        gimple_seq_add_stmt(seq, call);
    }

    /* 3. fprintf(stderr, "leave %s\n", func_name) */
    {
        tree format = build_string_ptr("leave %s\n");
        tree name = build_string_ptr(func_name);

        gcall* call = gimple_build_call(fprintf_fn, 3,
                                         stderr_var, format, name);
        gimple_seq_add_stmt(seq, call);
    }
}

/* Pass 数据 - 在 EH lowering 之前运行 */
const pass_data tracer_pass_data = {
    GIMPLE_PASS,
    "func_tracer",
    OPTGROUP_NONE,
    TV_NONE,
    PROP_gimple_any,    /* 只需要 GIMPLE 形式 */
    0, 0, 0, 0
};

/*
 * 在 gimple_seq 中的所有 return 语句前插入 leave
 */
static void insert_leave_before_returns(gimple_seq* seq, const char* func_name)
{
    if (!*seq)
        return;

    gimple_stmt_iterator gsi;
    for (gsi = gsi_start(*seq); !gsi_end_p(gsi); ) {
        gimple* stmt = gsi_stmt(gsi);

        /* 递归处理嵌套结构 */
        switch (gimple_code(stmt)) {
        case GIMPLE_BIND: {
            gbind* bind = as_a<gbind*>(stmt);
            gimple_seq body = gimple_bind_body(bind);
            insert_leave_before_returns(&body, func_name);
            gimple_bind_set_body(bind, body);
            break;
        }
        case GIMPLE_TRY: {
            gtry* try_stmt = as_a<gtry*>(stmt);
            gimple_seq eval = gimple_try_eval(try_stmt);
            gimple_seq cleanup = gimple_try_cleanup(try_stmt);
            insert_leave_before_returns(&eval, func_name);
            insert_leave_before_returns(&cleanup, func_name);
            gimple_try_set_eval(try_stmt, eval);
            gimple_try_set_cleanup(try_stmt, cleanup);
            break;
        }
        case GIMPLE_CATCH: {
            gcatch* catch_stmt = as_a<gcatch*>(stmt);
            gimple_seq handler = gimple_catch_handler(catch_stmt);
            insert_leave_before_returns(&handler, func_name);
            gimple_catch_set_handler(catch_stmt, handler);
            break;
        }
        case GIMPLE_EH_FILTER: {
            geh_filter* filter = as_a<geh_filter*>(stmt);
            gimple_seq failure = gimple_eh_filter_failure(filter);
            insert_leave_before_returns(&failure, func_name);
            gimple_eh_filter_set_failure(filter, failure);
            break;
        }
        case GIMPLE_RETURN: {
            /* 在 return 前插入 leave */
            gimple_seq leave_seq = NULL;
            insert_leave_trace(&leave_seq, func_name);
            gsi_insert_seq_before(&gsi, leave_seq, GSI_SAME_STMT);
            break;
        }
        default:
            break;
        }

        gsi_next(&gsi);
    }
}

/* Pass 类 */
class func_tracer_pass : public gimple_opt_pass
{
public:
    func_tracer_pass(gcc::context* ctx)
        : gimple_opt_pass(tracer_pass_data, ctx)
    {}

    bool gate(function* fun) override
    {
        return check_should_instrument(fun->decl);
    }

    unsigned int execute(function* fun) override
    {
        tree fndecl = fun->decl;
        const char* func_name = lang_hooks.decl_printable_name(fndecl, 2);

        gimple_seq body = gimple_body(fndecl);
        if (!body)
            return 0;

        /* 创建 enter 序列 */
        gimple_seq enter_seq = NULL;
        insert_enter_trace(&enter_seq, func_name);

        /* 创建 finally 块（leave 序列） */
        gimple_seq finally_seq = NULL;
        insert_leave_trace(&finally_seq, func_name);

        /* 用 try-finally 包裹原始函数体 */
        gtry* try_finally = gimple_build_try(body, finally_seq, GIMPLE_TRY_FINALLY);

        /* 组合新的函数体：enter + try-finally */
        gimple_seq new_body = NULL;
        gimple_seq_add_seq(&new_body, enter_seq);
        gimple_seq_add_stmt(&new_body, try_finally);

        /* 设置新的函数体 */
        gimple_set_body(fndecl, new_body);

        return 0;
    }
};

/*
 * 解析插件参数
 */
static void parse_plugin_args(struct plugin_name_args* plugin_info)
{
    for (int i = 0; i < plugin_info->argc; i++) {
        if (strcmp(plugin_info->argv[i].key, "filter") == 0) {
            filter_library_path = plugin_info->argv[i].value;
        }
    }
}

/*
 * 插件初始化入口
 */
int plugin_init(struct plugin_name_args* plugin_info,
                struct plugin_gcc_version* version)
{
    if (!plugin_default_version_check(version, &gcc_version)) {
        error("incompatible GCC version");
        return 1;
    }

    parse_plugin_args(plugin_info);

    if (!load_filter_library(filter_library_path))
        return 1;

    struct plugin_info info = {
        .version = "1.0",
        .help = "Function tracer plugin"
    };
    register_callback(plugin_info->base_name, PLUGIN_INFO, nullptr, &info);

    /* 在 tree-lower 之后、tree-eh 之前运行，这样 try-finally 能被正确处理 */
    struct register_pass_info pass_info = {
        .pass = new func_tracer_pass(g),
        .reference_pass_name = "lower",
        .ref_pass_instance_number = 1,
        .pos_op = PASS_POS_INSERT_AFTER
    };
    register_callback(plugin_info->base_name,
                      PLUGIN_PASS_MANAGER_SETUP, nullptr, &pass_info);

    return 0;
}
