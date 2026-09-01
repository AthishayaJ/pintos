#ifndef THREADS_FIXED_POINT_H
#define THREADS_FIXED_POINT_H

/* 17.14 fixed-point number representation, as described in the
   Pintos documentation (B.6 Fixed-Point Real Arithmetic). */

typedef int32_t fixed_t;

#define FP_SHIFT_AMOUNT 14
#define FP_F (1 << FP_SHIFT_AMOUNT)   /* 16384 */

/* Convert integer to fixed point. */
#define FP_CONST(A) ((fixed_t)(A * FP_F))

/* Add two fixed-point numbers. */
#define FP_ADD(A, B) (A + B)

/* Subtract fixed-point B from fixed-point A. */
#define FP_SUB(A, B) (A - B)

/* Add fixed-point A and integer B. */
#define FP_ADD_INT(A, B) (A + B * FP_F)

/* Subtract integer B from fixed-point A. */
#define FP_SUB_INT(A, B) (A - B * FP_F)

/* Multiply two fixed-point numbers. */
#define FP_MULT(A, B) ((fixed_t)(((int64_t) A) * B / FP_F))

/* Multiply fixed-point A by integer B. */
#define FP_MULT_INT(A, B) (A * B)

/* Divide fixed-point A by fixed-point B. */
#define FP_DIV(A, B) ((fixed_t)((((int64_t) A) * FP_F) / B))

/* Divide fixed-point A by integer B. */
#define FP_DIV_INT(A, B) (A / B)

/* Convert fixed-point to integer, rounding toward zero. */
#define FP_INT_PART(A) (A / FP_F)

/* Convert fixed-point to integer, rounding to nearest. */
#define FP_ROUND(A) (A >= 0 ? ((A + FP_F / 2) / FP_F) : ((A - FP_F / 2) / FP_F))

#endif /* threads/fixed-point.h */