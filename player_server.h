#pragma once

#define PLAYER_URL "http://127.0.0.1:18764/player"

int player_server_start(void);
void player_server_poll(void);
void player_server_stop(void);
