#pragma once

/* Only the PRX has a second search location. */
#define QS_DATA_DIR "/data/VI-QSSR"
#ifndef QS_SETTINGS_PATH
#define QS_SETTINGS_PATH QS_DATA_DIR "/settings.txt"
#endif
#define QS_LOG_PATH QS_DATA_DIR "/payload.log"

#define QS_MODULE_NAME "libScePsmlMfsr2b"
#define QS_MODULE QS_MODULE_NAME ".prx"
#define QS_MODULE_PATH QS_DATA_DIR "/" QS_MODULE
#define QS_ALT_DIR "/data/QSSR"
#define QS_ALT_MODULE_PATH QS_ALT_DIR "/" QS_MODULE

/* The copy with the game's label. The same file name: a loaded module is looked up by it. */
#ifndef QS_MATCH_DIR
#define QS_MATCH_DIR QS_DATA_DIR "/matched"
#endif
#define QS_MATCH_PATH QS_MATCH_DIR "/" QS_MODULE
