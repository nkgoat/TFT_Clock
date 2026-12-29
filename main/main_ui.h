#pragma once
#include <Arduino.h>

void setTrack(const String &title, const String &artist,
              const String &album, int durationSec);
void setPlaying(bool playing);
void setElapsed(int sec);
void setElapsedFromAms(int sec);
void setConnectionState(bool connected);