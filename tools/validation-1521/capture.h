/* SPDX-License-Identifier: MIT
 * Only for the non-nxnative control in the standalone Android test.
 * The driver routes those records through liblog. Collect this test
 * process's records even if the device filters informational messages.
 */
#include <android/log.h>
#include <stdio.h>
#include <string.h>

static void
test_log(const struct __android_log_message *msg)
{
   if (msg->tag && msg->message && strcmp(msg->tag, "TurnipDuo") == 0) {
      fputs(msg->message, stderr);
   } else {
      __android_log_logd_logger(msg);
   }
}

static void __attribute__((constructor))
capture_driver_samples(void)
{
   __android_log_set_minimum_priority(ANDROID_LOG_INFO);
   __android_log_set_logger(test_log);
}
