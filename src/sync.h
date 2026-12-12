#pragma once
// Save files between players: joining/catching up (the host saves "CoopSync" and sends it; the joiner loads it)
// and sharing every save the host makes. Runs on the session thread; game commands go through RunOnGameThread.
#include <cstdint>
#include <vector>
#include <string>

using SyncSendFn = void (*)(uint64_t to, const void* data, uint32_t size);

void SyncOnRequest(uint64_t from);                               // host: a client asked for the game
void SyncOnPacket(uint64_t from, const void* data, uint32_t size);   // client: file packets from the host
void SyncTick(bool isHost, const std::vector<uint64_t>& clients, SyncSendFn send);
void SyncReset();
const char* SyncStatus();                                        // for the menu ("" when idle)
std::wstring SaveFolder();
void SyncDevLoopback();
