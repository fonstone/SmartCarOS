/**
 * @file    Compiler.h
 * @brief   SmartCarOs 编译器抽象（AUTOSAR Compiler Abstraction 子集）。
 *
 * 若同一翻译单元已包含 OS 的 ee_compiler.h，则复用其宏，避免重复定义。
 */

#ifndef COMPILER_H
#define COMPILER_H

/*==============================================================================
 * 存储类 / 链接属性
 *============================================================================*/
#ifndef AUTOMATIC
#define AUTOMATIC
#endif

#ifndef TYPEDEF
#define TYPEDEF
#endif

#ifndef STATIC
#define STATIC static
#endif

#ifndef INLINE
#if defined(__GNUC__)
#define INLINE static inline
#else
#define INLINE static
#endif
#endif

#ifndef LOCAL_INLINE
#define LOCAL_INLINE static inline
#endif

/*==============================================================================
 * 内存类（MemMap 占位；由 Lib_MemMap.h 打开/关闭段）
 *============================================================================*/
#ifndef CODE
#define CODE
#endif
#ifndef CONST
#define CONST const
#endif
#ifndef VAR_NOINIT
#define VAR_NOINIT
#endif
#ifndef VAR_POWER_ON_INIT
#define VAR_POWER_ON_INIT
#endif
#ifndef VAR_CLEARED
#define VAR_CLEARED
#endif
#ifndef COM_CODE
#define COM_CODE
#endif
#ifndef COM_CONST
#define COM_CONST const
#endif
#ifndef COM_VAR
#define COM_VAR
#endif

/*==============================================================================
 * AUTOSAR 函数/变量/指针宏
 *============================================================================*/
#ifndef FUNC
#define FUNC(rettype, memclass)                 rettype
#endif

#ifndef FUNC_P2CONST
#define FUNC_P2CONST(rettype, ptrclass, memclass)   const rettype *
#endif

#ifndef FUNC_P2VAR
#define FUNC_P2VAR(rettype, ptrclass, memclass)     rettype *
#endif

#ifndef VAR
#define VAR(vartype, memclass)                  vartype
#endif

#ifndef CONSTTYPE
#define CONSTTYPE(consttype, memclass)          const consttype
#endif

#ifndef P2VAR
#define P2VAR(ptrtype, memclass, ptrclass)      ptrtype *
#endif

#ifndef P2CONST
#define P2CONST(ptrtype, memclass, ptrclass)    const ptrtype *
#endif

#ifndef CONSTP2VAR
#define CONSTP2VAR(ptrtype, memclass, ptrclass) ptrtype * const
#endif

#ifndef CONSTP2CONST
#define CONSTP2CONST(ptrtype, memclass, ptrclass) const ptrtype * const
#endif

#ifndef P2FUNC
#define P2FUNC(rettype, ptrclass, fctname)      rettype (*fctname)
#endif

#ifndef CONSTP2FUNC
#define CONSTP2FUNC(rettype, ptrclass, fctname) rettype (* const fctname)
#endif

#endif /* COMPILER_H */
