#!/usr/bin/env racket
#lang racket

;; ============================================================================
;; 用户配置文件 - 可选的自定义路径
;; ============================================================================

(provide (all-defined-out))

;; GCC 编译器路径（设为 #f 使用自动检测）
(define gcc-custom-path #f)
;; 示例: (define gcc-custom-path "/usr/local/bin/g++-15")

;; GMP 库路径（设为 #f 使用自动检测）
(define gmp-custom-include-path #f)
(define gmp-custom-lib-path #f)

;; MPC 库路径
(define mpc-custom-include-path #f)
(define mpc-custom-lib-path #f)

;; MPFR 库路径
(define mpfr-custom-include-path #f)
(define mpfr-custom-lib-path #f)
