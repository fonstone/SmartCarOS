/**
 * @file    test_main.c
 * @brief   SmartCarOs 主机测试入口。
 */

#include "test_framework.h"

int Test_Total;
int Test_Failed;

void run_lib_tests(void);
void run_bsw_tests(void);
void run_comm_stack_tests(void);
void run_nm_stack_tests(void);
void run_diag_stack_tests(void);
void run_crypto_stack_tests(void);
void run_cal_stack_tests(void);
void run_deferred_items_tests(void);
void run_os_startup_tests(void);
void run_os_extension_tests(void);
void run_os_memory_protection_tests(void);
void run_bsw_dfx_tests(void);
void run_bsw_services_tests(void);

int main(void)
{
    run_lib_tests();
    run_bsw_tests();
    run_comm_stack_tests();
    run_nm_stack_tests();
    run_diag_stack_tests();
    run_crypto_stack_tests();
    run_cal_stack_tests();
    run_deferred_items_tests();
    run_os_startup_tests();
    run_os_extension_tests();
    run_os_memory_protection_tests();
    run_bsw_dfx_tests();
    run_bsw_services_tests();

    printf("\n%d tests, %d failure(s)\n", Test_Total, Test_Failed);
    return (Test_Failed == 0) ? 0 : 1;
}
