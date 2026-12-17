#ifndef SG_TEST_TESTS_TCC_FAKES_STDATOMIC_H
#define SG_TEST_TESTS_TCC_FAKES_STDATOMIC_H
// Single-threaded storage tests only. Production uses ESP-IDF C11 atomics.
#define _Atomic
#define atomic_store(pointer, value) (*(pointer) = (value))
#define atomic_load(pointer) (*(pointer))

#endif
