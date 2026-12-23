#pragma once
#include "../m17_policy.h"

/* One switch only. The legacy active blob remains the recovery copy. */
typedef struct {
 int (*get)(void *ctx,const char *key,void *value,size_t *length); /* 0 found, 1 absent, -1 error */
 int (*put)(void *ctx,const char *key,const void *value,size_t length); /* durable commit */
 void *ctx;
} m17_rotation_io;

enum {
 M17_ROT_OK=0,
 M17_ROT_INVALID=-1,
 M17_ROT_ALREADY_PRESENT=-2,
 M17_ROT_STAGE_FAILED=-3,
 M17_ROT_STAGE_UNKNOWN=-4,
 M17_ROT_SWITCH_UNKNOWN=-5,
 M17_ROT_SPACE_LOW=-6,
};

int m17_rotation_candidate_valid(const m17_config *old_config,
                                 const m17_config *candidate,
                                 int (*token_valid)(const char *),
                                 int (*chat_valid)(const char *));
/* selector_state: 1 absent, 0 present, -1 read failure. Returns 0 old, 1 new, -1 stop. */
int m17_rotation_select(int selector_state,unsigned char selected,
                        const m17_config *old_config,const m17_config *candidate,
                        int (*token_valid)(const char *),
                        int (*chat_valid)(const char *));
int m17_rotation_stage_once(m17_rotation_io io,const m17_config *old_config,
                            const m17_config *candidate,unsigned free_entries,
                            int (*token_valid)(const char *),
                            int (*chat_valid)(const char *));
/* No automatic caller: future reviewed input path must invoke exactly once. */
int m17_rotation_commit_telegram_once(const char *token,const char *chat);
/* Manual-only rollback to preserved active; never called on failure automatically. */
int m17_rotation_revert_to_active_once(void);
