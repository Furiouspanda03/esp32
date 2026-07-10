#pragma once
#include <stdbool.h>

#define AUTH_TOKEN_LEN 32

void auth_init(void);
bool auth_check(const char *user, const char *pass);
bool auth_token_valid(const char *token);

/* Returns the active session token (generate on login) */
const char *auth_get_token(void);
void auth_generate_token(void);
void auth_invalidate_token(void);

/* Change credentials (persisted to NVS) */
void auth_set_credentials(const char *user, const char *pass);
