#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <functional>
#include "AppConfig.h"
#include "DisplayHardware.h"
#include "HAClient.h"

enum class VoiceState : uint8_t {
    OFF = 0,
    ARMED_WAKE_WORD,   // Listening locally for "Okay Nabu"
    LISTENING_COMMAND, // Streaming speech PCM to Home Assistant STT
    PROCESSING,        // Waiting for HA STT / Intent / TTS
    SPEAKING,          // Playing Assist TTS response on speaker
    RESULT_HOLD,       // Showing final reply briefly before closing overlay
    ERROR_HOLD         // Showing error briefly before closing overlay
};

struct VoiceUiSnapshot {
    VoiceState state = VoiceState::OFF;
    bool wakeWordEnabled = true;
    bool ttsEnabled = true;
    bool modelReady = false;
    bool micSignalOk = true;
    uint8_t micLevelPct = 0; // 0..100 live VU meter
    uint8_t lastWakeProb = 0;
    uint8_t micGain = 6;
    String statusLine;
    String transcript;
    String responseText;
};

class VoiceAssistant {
public:
    using UiUpdateCallback = std::function<void(const VoiceUiSnapshot &snap, bool openOverlay, bool closeOverlay)>;

    bool begin(DisplayHardware *hw, HAClient *ha, const AppConfig &cfg);
    void applyConfig(const AppConfig &cfg, bool dndActive);
    void setDndActive(bool dndActive);
    void setUiCallback(UiUpdateCallback cb) { _onUi = cb; }

    // Called from Core 1 Arduino loop() — drains audio ring buffer to HA WebSocket & drives UI transitions
    void loop();

    // Trigger voice command immediately (Push-to-Talk button or Serial CLI)
    bool triggerPushToTalk();
    void finishListeningNow();
    void cancelSession();

    VoiceUiSnapshot getSnapshot() const;
    VoiceState state() const { return _state; }
    bool isWakeWordArmed() const { return _state == VoiceState::ARMED_WAKE_WORD; }
    bool isOverlayActive() const {
        return _state == VoiceState::LISTENING_COMMAND ||
               _state == VoiceState::PROCESSING ||
               _state == VoiceState::SPEAKING ||
               _state == VoiceState::RESULT_HOLD ||
               _state == VoiceState::ERROR_HOLD;
    }

private:
    static constexpr uint32_t SAMPLE_RATE = 16000;
    static constexpr size_t   STREAM_RING_SAMPLES = 32768; // 2.048s PSRAM buffer @ 16kHz

    DisplayHardware *_hw = nullptr;
    HAClient *_ha = nullptr;
    UiUpdateCallback _onUi;

    mutable SemaphoreHandle_t _mtx = nullptr;
    TaskHandle_t _taskHandle = nullptr;

    volatile VoiceState _state = VoiceState::OFF;
    volatile bool _wakeEnabled = true;
    volatile bool _ttsEnabled = true;
    volatile bool _dndActive = false;
    volatile uint8_t _micGain = 6;
    volatile bool _modelReady = false;
    volatile bool _micSignalOk = true;
    volatile uint8_t _micLevelPct = 0;
    volatile uint8_t _lastWakeProb = 0;

    // Cross-core flags (Core 0 audio task <-> Core 1 main loop)
    volatile bool _wakeDetectedFlag = false;
    volatile bool _localSilenceEndFlag = false;
    volatile bool _resetWakeModelFlag = false;

    // PSRAM PCM ring buffer (Core 0 producer -> Core 1 WebSocket consumer)
    int16_t *_ringBuf = nullptr;
    volatile size_t _ringHead = 0;
    volatile size_t _ringTail = 0;

    // Session state (Core 1)
    unsigned long _stateEnterMs = 0;
    unsigned long _lastLevelUiMs = 0;
    bool _speechStarted = false;
    bool _audioFinishedSent = false;
    bool _pendingTtsPlay = false;
    String _pendingTtsUrl;
    String _pendingTtsMime;
    String _statusLine = "Say \"Okay Nabu\" or tap Mic";
    String _transcript;
    String _responseText;

    static void audioTaskEntry(void *arg);
    void audioTaskLoop();

    void startSessionInternal(bool fromWakeWord);
    void handleAssistEvent(AssistEventType type, const String &text, const String &extra);
    void notifyUi(bool openOverlay = false, bool closeOverlay = false);

    void ringClear();
    void ringPush(const int16_t *samples, size_t count);
    size_t ringPop(int16_t *dst, size_t maxSamples);

    bool playTtsFromUrl(const String &url, const String &mimeHint);
    bool decodeAndPlayWav(const uint8_t *data, size_t len);
    bool decodeAndPlayMp3(const uint8_t *data, size_t len);
};
