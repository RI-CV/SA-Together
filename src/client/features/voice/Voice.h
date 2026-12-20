#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace coop {

bool VoiceIsSpeaking(uint8_t playerId);  // a voice frame of this player was played in the last moment
bool VoiceIsTransmitting();              // the local microphone is being sent

// Another player's voice as we hear it, kept by its nickname in coop.ini ([voice] volumes = Nick:70,Other:150 and
// [voice] muted = Nick2,Nick3): its own volume, 0-200 % over the general one (100 when none was set), and whether it is
// muted. Its volume is kept while it is muted.
constexpr int kVoiceVolumeMax = 200;
int VoiceVolumeOf(const std::string& nick);
bool VoiceMutedOf(const std::string& nick);
void SetVoiceVolumeOf(const std::string& nick, int percent);
void SetVoiceMutedOf(const std::string& nick, bool muted);
// the same by the player's number (the F2 window)
float VoicePlayerVolume(uint8_t playerId);  // 0 to 2, on top of the volume of all
bool VoicePlayerMuted(uint8_t playerId);
void SetVoicePlayer(uint8_t playerId, float volume, bool muted);

// the sound devices by name, for the F9 window. Windows is asked on the voice's own thread: empty until it answered
struct VoiceDevices {
    std::vector<std::string> microphones, speakers;
};
void VoiceAskDevices();  // the window opened: ask again
VoiceDevices VoiceKnownDevices();
void VoiceDevicesChosen();  // Cfg().micName or speakerName changed
float VoiceMicLevel();      // how loud the microphone is now, 0 to 1, its gain in; -1: it is not open

}  // namespace coop
