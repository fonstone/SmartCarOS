/**
 * @file    ee_oscfg.h
 * @brief   Host multicore OS test configuration (3 AUTOSAR cores).
 */

#ifndef OSEE_OSCFG_H
#define OSEE_OSCFG_H

#define OSEE_USED_CORES 3U
#define OSEE_HAS_EVENTS
#define OSEE_HAS_RESOURCES
#define OSEE_EXTENDED_STATUS
#define OSEE_HAS_ERRORHOOK
#define OSEE_HAS_STARTUPHOOK
#define OSEE_HAS_SHUTDOWNHOOK
#define OSEE_TASK_ARRAY_SIZE 8U
#define OSEE_SN_ARRAY_SIZE 24U
#define OSEE_SPINLOCK_NUMBER 4U

#endif /* OSEE_OSCFG_H */
