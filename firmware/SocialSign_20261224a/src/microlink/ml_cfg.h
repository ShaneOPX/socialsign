/* Build settings for the Arduino build of MicroLink (Tailscale client).
 * They replace the ESP-IDF menuconfig values that MicroLink normally reads from
 * sdkconfig.h. A Kconfig "bool n" is left undefined. S3 build only. */
#pragma once
#include "sdkconfig.h"
/* MicroLink is built for the ESP32-S3 board only; on the ESP32-D these files compile to nothing. */
#if CONFIG_IDF_TARGET_ESP32S3
#define ML_ENABLED 1
#else
#define ML_ENABLED 0
#endif
#define WIREGUARD_CRYPTO_REFC          1
#define CONFIG_ML_MAX_PEERS            8
#define CONFIG_ML_NVS_MAX_PEERS        16
#define CONFIG_ML_FILTER_MAX_ENTRIES   256
#define CONFIG_ML_DERP_VERIFY_CERT     1
#define CONFIG_ML_DERP_REGION          9
#define CONFIG_ML_PRIORITY_PEER_IP     ""
#define CONFIG_ML_H2_BUFFER_SIZE_KB    64
#define CONFIG_ML_JSON_BUFFER_SIZE_KB  64
#define CONFIG_ML_ADVERTISE_ROUTES     ""
#define CONFIG_ML_UDP_RX_TASK_PRIO     5
#define CONFIG_ML_STOP_TIMEOUT_MS      30000
#define CONFIG_ML_LOG_LEVEL            3
#define CONFIG_ML_DEVICE_NAME          ""
#define CONFIG_ML_CTRL_HOST            "controlplane.tailscale.com"
#define CONFIG_ML_CTRL_TLS_VERIFY_CERT 1
#define CONFIG_ML_CTRL_NOISE_PUBKEY_HEX ""
#define CONFIG_ML_CONFIG_MAX_ALLOWED_PEERS 16
