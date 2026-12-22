#include "VoiceAssistant.h"
#include <cmath>
#include <cstring>

#ifdef HAS_MICRO_WAKE_WORD
#include <frontend.h>
#include <frontend_util.h>
#include <tensorflow/lite/micro/micro_allocator.h>
#include <tensorflow/lite/micro/micro_interpreter.h>
#include <tensorflow/lite/micro/micro_mutable_op_resolver.h>
#include <tensorflow/lite/micro/micro_resource_variable.h>
#include <tensorflow/lite/micro/schema/schema_generated.h>
#include <okay_nabu_model.h>

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#include <minimp3.h>
#endif

namespace {

static constexpr uint8_t  PREPROCESSOR_FEATURE_SIZE = 40;
static constexpr uint8_t  FEATURE_DURATION_MS       = 30;
static constexpr uint8_t  FEATURE_STEP_MS           = 10;
static constexpr size_t   SLIDING_WINDOW_SIZE       = 5;
// Probability cutoff out of 255 (~0.91 matches well across desktop PDM microphones)
static constexpr uint8_t  WAKE_PROB_CUTOFF          = 232;
static constexpr int16_t  WAKE_IGNORE_SLICES        = 75;

#ifdef HAS_MICRO_WAKE_WORD
struct NabuDetector {
    FrontendConfig feConfig{};
    FrontendState  feState{};
    bool feReady = false;

    tflite::MicroMutableOpResolver<20> opResolver;
    uint8_t *varArena = nullptr;
    uint8_t *tensorArena = nullptr;
    size_t tensorArenaSize = 40960;
    tflite::MicroAllocator *varAlloc = nullptr;
    tflite::MicroResourceVariables *resVars = nullptr;
    tflite::MicroInterpreter *interpreter = nullptr;

    uint8_t recentProbs[SLIDING_WINDOW_SIZE] = {0};
    size_t probIdx = 0;
    uint8_t strideStep = 0;
    int16_t ignoreWindows = -WAKE_IGNORE_SLICES;
    bool ready = false;

    bool init() {
        feConfig.window.size_ms = FEATURE_DURATION_MS;
        feConfig.window.step_size_ms = FEATURE_STEP_MS;
        feConfig.filterbank.num_channels = PREPROCESSOR_FEATURE_SIZE;
        feConfig.filterbank.lower_band_limit = 125.0f;
        feConfig.filterbank.upper_band_limit = 7500.0f;
        feConfig.noise_reduction.smoothing_bits = 10;
        feConfig.noise_reduction.even_smoothing = 0.025f;
        feConfig.noise_reduction.odd_smoothing = 0.06f;
        feConfig.noise_reduction.min_signal_remaining = 0.05f;
        feConfig.pcan_gain_control.enable_pcan = 1;
        feConfig.pcan_gain_control.strength = 0.95f;
        feConfig.pcan_gain_control.offset = 80.0f;
        feConfig.pcan_gain_control.gain_bits = 21;
        feConfig.log_scale.enable_log = 1;
        feConfig.log_scale.scale_shift = 6;

        if (!FrontendPopulateState(&feConfig, &feState, 16000)) {
            Serial.println("[voice] FrontendPopulateState failed");
            return false;
        }
        feReady = true;

        if (opResolver.AddCallOnce() != kTfLiteOk) return false;
        if (opResolver.AddVarHandle() != kTfLiteOk) return false;
        if (opResolver.AddReshape() != kTfLiteOk) return false;
        if (opResolver.AddReadVariable() != kTfLiteOk) return false;
        if (opResolver.AddStridedSlice() != kTfLiteOk) return false;
        if (opResolver.AddConcatenation() != kTfLiteOk) return false;
        if (opResolver.AddAssignVariable() != kTfLiteOk) return false;
        if (opResolver.AddConv2D() != kTfLiteOk) return false;
        if (opResolver.AddMul() != kTfLiteOk) return false;
        if (opResolver.AddAdd() != kTfLiteOk) return false;
        if (opResolver.AddMean() != kTfLiteOk) return false;
        if (opResolver.AddFullyConnected() != kTfLiteOk) return false;
        if (opResolver.AddLogistic() != kTfLiteOk) return false;
        if (opResolver.AddQuantize() != kTfLiteOk) return false;
        if (opResolver.AddDepthwiseConv2D() != kTfLiteOk) return false;
        if (opResolver.AddAveragePool2D() != kTfLiteOk) return false;
        if (opResolver.AddMaxPool2D() != kTfLiteOk) return false;
        if (opResolver.AddPad() != kTfLiteOk) return false;
        if (opResolver.AddPack() != kTfLiteOk) return false;
        if (opResolver.AddSplitV() != kTfLiteOk) return false;

        const tflite::Model *model = tflite::GetModel(g_okay_nabu_tflite);
        if (!model || model->version() != TFLITE_SCHEMA_VERSION) {
            Serial.println("[voice] Invalid Okay Nabu TFLite schema");
            return false;
        }

        // Allocate variable arena & tensor arena in PSRAM (or internal RAM if plenty available)
        varArena = (uint8_t *)heap_caps_aligned_alloc(16, 2048, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (!varArena) varArena = (uint8_t *)ps_malloc(2048);

        // Internal SRAM gives ~3x faster ESP-NN SIMD execution and only needs 40 KB (we have >200 KB free!)
        if (ESP.getFreeHeap() > 130000) {
            tensorArena = (uint8_t *)heap_caps_aligned_alloc(16, tensorArenaSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        }
        if (!tensorArena) {
            tensorArena = (uint8_t *)ps_malloc(tensorArenaSize);
        }
        if (!varArena || !tensorArena) {
            Serial.println("[voice] Failed to allocate TFLite arenas");
            return false;
        }

        varAlloc = tflite::MicroAllocator::Create(varArena, 2048);
        resVars  = tflite::MicroResourceVariables::Create(varAlloc, 24);
        interpreter = new tflite::MicroInterpreter(model, opResolver, tensorArena, tensorArenaSize, resVars);

        if (interpreter->AllocateTensors() != kTfLiteOk) {
            Serial.println("[voice] AllocateTensors() failed for Okay Nabu");
            return false;
        }

        TfLiteTensor *in = interpreter->input(0);
        TfLiteTensor *out = interpreter->output(0);
        if (!in || !out || in->dims->size != 3 || in->dims->data[2] != PREPROCESSOR_FEATURE_SIZE) {
            Serial.println("[voice] Unexpected Okay Nabu tensor dimensions");
            return false;
        }

        reset();
        ready = true;
        Serial.printf("[voice] 'Okay Nabu' microWakeWord ready (arena used: %u / %u B, stride=%d)\n",
                      (unsigned)interpreter->arena_used_bytes(), (unsigned)tensorArenaSize,
                      in->dims->data[1]);
        return true;
    }

    void reset() {
        memset(recentProbs, 0, sizeof(recentProbs));
        probIdx = 0;
        strideStep = 0;
        ignoreWindows = -WAKE_IGNORE_SLICES;
        if (feReady) {
            FrontendReset(&feState);
        }
    }

    // Feed 16 kHz PCM samples; returns true if 'Okay Nabu' triggered!
    bool feedSamples(const int16_t *samples, size_t count, uint8_t &outLatestProb) {
        if (!ready) return false;

        size_t offset = 0;
        while (offset < count) {
            size_t consumed = 0;
            FrontendOutput feOut = FrontendProcessSamples(&feState, samples + offset, count - offset, &consumed);
            if (consumed == 0) break;
            offset += consumed;

            if (feOut.size != PREPROCESSOR_FEATURE_SIZE) {
                continue;
            }

            int8_t features[PREPROCESSOR_FEATURE_SIZE];
            for (size_t i = 0; i < PREPROCESSOR_FEATURE_SIZE; i++) {
                // Exact microWakeWord v2 quantization scaling: (val * 256) / 666 - 128
                int32_t v = (((int32_t)feOut.values[i] * 256) + 333) / 666 - 128;
                if (v < -128) v = -128;
                if (v > 127)  v = 127;
                features[i] = (int8_t)v;
            }

            TfLiteTensor *input = interpreter->input(0);
            uint8_t stride = (uint8_t)input->dims->data[1];
            strideStep = strideStep % stride;

            int8_t *inData = tflite::GetTensorData<int8_t>(input);
            memcpy(inData + (PREPROCESSOR_FEATURE_SIZE * strideStep), features, PREPROCESSOR_FEATURE_SIZE);
            strideStep++;

            if (strideStep >= stride) {
                if (interpreter->Invoke() != kTfLiteOk) {
                    continue;
                }
                TfLiteTensor *output = interpreter->output(0);
                uint8_t prob = output->data.uint8[0];
                outLatestProb = prob;

                probIdx = (probIdx + 1) % SLIDING_WINDOW_SIZE;
                recentProbs[probIdx] = prob;

                if (prob < WAKE_PROB_CUTOFF) {
                    if (ignoreWindows < 0) ignoreWindows++;
                }

                if (ignoreWindows >= 0) {
                    uint32_t sum = 0;
                    for (size_t k = 0; k < SLIDING_WINDOW_SIZE; k++) sum += recentProbs[k];
                    if (sum > (uint32_t)WAKE_PROB_CUTOFF * SLIDING_WINDOW_SIZE) {
                        Serial.printf("[voice] Wake word 'Okay Nabu' detected! (avg=%u/255)\n",
                                      (unsigned)(sum / SLIDING_WINDOW_SIZE));
                        reset();
                        return true;
                    }
                }
            }
        }
        return false;
    }
};
#endif

} // namespace

bool VoiceAssistant::begin(DisplayHardware *hw, HAClient *ha, const AppConfig &cfg) {
    _hw = hw;
    _ha = ha;
    if (!_mtx) _mtx = xSemaphoreCreateMutex();

    if (!_ringBuf) {
        _ringBuf = (int16_t *)ps_malloc(STREAM_RING_SAMPLES * sizeof(int16_t));
        if (!_ringBuf) _ringBuf = (int16_t *)malloc(STREAM_RING_SAMPLES * sizeof(int16_t));
    }

    if (_ha) {
        _ha->setAssistCallback([this](AssistEventType type, const String &text, const String &extra) {
            this->handleAssistEvent(type, text, extra);
        });
    }

    _wakeEnabled = cfg.voiceEnabled;
    _ttsEnabled  = cfg.voiceTtsEnabled;
    _micGain     = constrain(cfg.voiceMicGain, (uint8_t)1, (uint8_t)16);
    _state       = _wakeEnabled ? VoiceState::ARMED_WAKE_WORD : VoiceState::OFF;
    _statusLine  = _wakeEnabled ? "Say \"Okay Nabu\" or tap Mic" : "Tap Mic to speak";

    if (!_taskHandle && _hw && DisplayHardware::HAS_AUDIO) {
        xTaskCreatePinnedToCore(
            audioTaskEntry,
            "VoiceNabu",
            16384,
            this,
            2,
            &_taskHandle,
            0 // Core 0 — keeps Core 1 UI & LovyanGFX 100% smooth!
        );
    }
    return true;
}

void VoiceAssistant::applyConfig(const AppConfig &cfg, bool dndActive) {
    _wakeEnabled = cfg.voiceEnabled;
    _ttsEnabled  = cfg.voiceTtsEnabled;
    _micGain     = constrain(cfg.voiceMicGain, (uint8_t)1, (uint8_t)16);
    _dndActive   = dndActive;

    if (!isOverlayActive()) {
        bool arm = (_wakeEnabled && !_dndActive);
        _state = arm ? VoiceState::ARMED_WAKE_WORD : VoiceState::OFF;
        _statusLine = arm ? "Say \"Okay Nabu\" or tap Mic"
                          : (_dndActive && _wakeEnabled ? "Wake word paused (DnD)" : "Tap Mic to speak");
        _resetWakeModelFlag = true;
    }
}

void VoiceAssistant::setDndActive(bool dndActive) {
    if (_dndActive == dndActive) return;
    _dndActive = dndActive;
    if (!isOverlayActive()) {
        bool arm = (_wakeEnabled && !_dndActive);
        _state = arm ? VoiceState::ARMED_WAKE_WORD : VoiceState::OFF;
        _statusLine = arm ? "Say \"Okay Nabu\" or tap Mic"
                          : (_dndActive && _wakeEnabled ? "Wake word paused (DnD)" : "Tap Mic to speak");
        _resetWakeModelFlag = true;
    }
}

void VoiceAssistant::ringClear() {
    _ringHead = 0;
    _ringTail = 0;
}

void VoiceAssistant::ringPush(const int16_t *samples, size_t count) {
    if (!_ringBuf || !samples || count == 0) return;
    size_t head = _ringHead;
    size_t tail = _ringTail;
    for (size_t i = 0; i < count; i++) {
        size_t next = (head + 1) % STREAM_RING_SAMPLES;
        if (next == tail) {
            // Drop oldest sample on overflow
            tail = (tail + 1) % STREAM_RING_SAMPLES;
        }
        _ringBuf[head] = samples[i];
        head = next;
    }
    _ringTail = tail;
    _ringHead = head;
}

size_t VoiceAssistant::ringPop(int16_t *dst, size_t maxSamples) {
    if (!_ringBuf || !dst || maxSamples == 0) return 0;
    size_t head = _ringHead;
    size_t tail = _ringTail;
    size_t got = 0;
    while (tail != head && got < maxSamples) {
        dst[got++] = _ringBuf[tail];
        tail = (tail + 1) % STREAM_RING_SAMPLES;
    }
    _ringTail = tail;
    return got;
}

void VoiceAssistant::audioTaskEntry(void *arg) {
    static_cast<VoiceAssistant *>(arg)->audioTaskLoop();
}

void VoiceAssistant::audioTaskLoop() {
#ifdef HAS_MICRO_WAKE_WORD
    NabuDetector *detector = new NabuDetector();
    _modelReady = detector->init();
#else
    _modelReady = false;
#endif

    static constexpr size_t FRAME_SAMPLES = 320; // 20 ms @ 16 kHz
    int16_t rawBuf[FRAME_SAMPLES];
    int16_t procBuf[FRAME_SAMPLES];

    int32_t dcEstimate = 0;
    bool dcPrimed = false;
    uint32_t flatFrames = 0;

    // Local command-mode silence endpointing trackers
    bool wasListeningCmd = false;
    bool cmdSpeechSeen = false;
    uint32_t cmdFramesTotal = 0;
    uint32_t cmdSilentFrames = 0;
    float noiseFloorRms = 180.0f;

    while (true) {
        VoiceState st = _state;
        bool needMic = (st == VoiceState::ARMED_WAKE_WORD || st == VoiceState::LISTENING_COMMAND);

        if (!needMic || !_hw) {
            if (_hw && _hw->isMicRunning() && st == VoiceState::OFF) {
                _hw->stopMic();
            }
            _micLevelPct = 0;
            wasListeningCmd = false;
            vTaskDelay(pdMS_TO_TICKS(40));
            continue;
        }

        if (!_hw->isMicRunning()) {
            if (!_hw->startMic(SAMPLE_RATE)) {
                vTaskDelay(pdMS_TO_TICKS(250));
                continue;
            }
            dcPrimed = false;
        }

        if (_resetWakeModelFlag) {
            _resetWakeModelFlag = false;
#ifdef HAS_MICRO_WAKE_WORD
            if (detector) detector->reset();
#endif
        }

        size_t got = _hw->readMicSamples(rawBuf, FRAME_SAMPLES, 45);
        if (got == 0) {
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }

        int16_t minRaw = rawBuf[0], maxRaw = rawBuf[0];
        if (!dcPrimed) {
            int64_t sum = 0;
            for (size_t i = 0; i < got; i++) sum += rawBuf[i];
            dcEstimate = (int32_t)(sum / (int64_t)got);
            dcPrimed = true;
        }

        int32_t gain = (int32_t)_micGain;
        uint64_t sumSq = 0;
        for (size_t i = 0; i < got; i++) {
            int16_t r = rawBuf[i];
            if (r < minRaw) minRaw = r;
            if (r > maxRaw) maxRaw = r;

            // High-pass DC blocker + clean digital gain with saturation
            dcEstimate += ((int32_t)r - dcEstimate) >> 6;
            int32_t ac = ((int32_t)r - dcEstimate) * gain;
            if (ac > INT16_MAX) ac = INT16_MAX;
            if (ac < INT16_MIN) ac = INT16_MIN;
            procBuf[i] = (int16_t)ac;
            sumSq += (uint64_t)((int64_t)ac * (int64_t)ac);
        }

        // Check whether rear S1/S0 hardware switch routes GPIOs 19/20 to PDM Mic
        if ((int32_t)maxRaw - (int32_t)minRaw <= 1) {
            if (flatFrames < 500) flatFrames++;
            if (flatFrames >= 75) _micSignalOk = false; // 1.5s of dead-flat samples
        } else {
            flatFrames = 0;
            _micSignalOk = true;
        }

        float rms = sqrtf((float)sumSq / (float)got);
        int pct = (int)roundf((rms / 5500.0f) * 100.0f);
        _micLevelPct = (uint8_t)constrain(pct, 0, 100);

        if (st == VoiceState::ARMED_WAKE_WORD) {
            wasListeningCmd = false;
            // Track ambient room noise floor smoothly while idle
            noiseFloorRms = noiseFloorRms * 0.96f + rms * 0.04f;
            if (noiseFloorRms < 80.0f) noiseFloorRms = 80.0f;
            if (noiseFloorRms > 1800.0f) noiseFloorRms = 1800.0f;

#ifdef HAS_MICRO_WAKE_WORD
            uint8_t prob = _lastWakeProb;
            if (detector && detector->feedSamples(procBuf, got, prob)) {
                _lastWakeProb = prob;
                _wakeDetectedFlag = true;
                vTaskDelay(pdMS_TO_TICKS(30));
            } else {
                _lastWakeProb = prob;
            }
#endif
        } else if (st == VoiceState::LISTENING_COMMAND) {
            if (!wasListeningCmd) {
                wasListeningCmd = true;
                cmdSpeechSeen = false;
                cmdFramesTotal = 0;
                cmdSilentFrames = 0;
            }
            ringPush(procBuf, got);
            cmdFramesTotal++;

            // Ignore first 140 ms (7 frames) after wake chime so speaker tail never false-triggers VAD
            if (cmdFramesTotal > 7) {
                float speechThresh = max(420.0f, noiseFloorRms * 2.3f);
                if (rms > speechThresh) {
                    cmdSpeechSeen = true;
                    cmdSilentFrames = 0;
                } else if (cmdSpeechSeen) {
                    cmdSilentFrames++;
                    // ~1.15s of post-speech silence -> end of command!
                    if (cmdSilentFrames >= 58) {
                        _localSilenceEndFlag = true;
                    }
                } else if (cmdFramesTotal >= 210) {
                    // ~4.2s with no speech detected -> stop listening
                    _localSilenceEndFlag = true;
                }
            }
            // Hard cap at 8.0s (400 x 20ms frames)
            if (cmdFramesTotal >= 400) {
                _localSilenceEndFlag = true;
            }
        }
    }
}

VoiceUiSnapshot VoiceAssistant::getSnapshot() const {
    VoiceUiSnapshot s;
    if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
    s.state           = _state;
    s.wakeWordEnabled = _wakeEnabled;
    s.ttsEnabled      = _ttsEnabled;
    s.modelReady      = _modelReady;
    s.micSignalOk     = _micSignalOk;
    s.micLevelPct     = _micLevelPct;
    s.lastWakeProb    = _lastWakeProb;
    s.micGain         = _micGain;
    s.statusLine      = _statusLine;
    s.transcript      = _transcript;
    s.responseText    = _responseText;
    if (_mtx) xSemaphoreGive(_mtx);
    return s;
}

void VoiceAssistant::notifyUi(bool openOverlay, bool closeOverlay) {
    if (_onUi) {
        _onUi(getSnapshot(), openOverlay, closeOverlay);
    }
}

void VoiceAssistant::startSessionInternal(bool fromWakeWord) {
    if (!_ha || !_ha->isConnected()) {
        if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
        _state = VoiceState::ERROR_HOLD;
        _stateEnterMs = millis();
        _statusLine = "Home Assistant not connected";
        _transcript = "";
        _responseText = "Connect Wi-Fi & Home Assistant first.";
        if (_mtx) xSemaphoreGive(_mtx);

        if (_hw && _ttsEnabled) _hw->playChime(ChimeType::ERROR_TONE);
        notifyUi(true, false);
        return;
    }

    ringClear();
    _localSilenceEndFlag = false;
    _speechStarted = false;
    _audioFinishedSent = false;
    _pendingTtsPlay = false;
    _pendingTtsUrl = "";
    _pendingTtsMime = "";

    if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
    _transcript = "";
    _responseText = "";
    _statusLine = !_micSignalOk
                      ? "Check rear S1/S0 switch = MIC & SPK (0,0)"
                      : (fromWakeWord ? "\"Okay Nabu\" heard - Speak now..." : "Listening - Speak your command...");
    _state = VoiceState::LISTENING_COMMAND;
    _stateEnterMs = millis();
    if (_mtx) xSemaphoreGive(_mtx);

    notifyUi(true, false);

    // Play rising wake chime BEFORE opening mic recording stream
    if (_hw && _ttsEnabled) {
        _hw->playChime(ChimeType::WAKE);
    }
    ringClear();

    if (!_ha->startAssistPipeline(SAMPLE_RATE, _ttsEnabled, fromWakeWord ? "okay nabu" : "")) {
        if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
        _state = VoiceState::ERROR_HOLD;
        _stateEnterMs = millis();
        _statusLine = "Assist pipeline failed to start";
        _responseText = "Verify Home Assistant Assist is enabled.";
        if (_mtx) xSemaphoreGive(_mtx);
        notifyUi(false, false);
    }
}

bool VoiceAssistant::triggerPushToTalk() {
    if (isOverlayActive()) {
        if (_state == VoiceState::LISTENING_COMMAND) {
            finishListeningNow();
            return true;
        }
        cancelSession();
        return false;
    }
    startSessionInternal(false);
    return true;
}

void VoiceAssistant::finishListeningNow() {
    if (_state != VoiceState::LISTENING_COMMAND) return;
    if (_ha && !_audioFinishedSent) {
        // Flush any remaining buffered samples first
        int16_t chunk[512];
        while (_ha->hasAssistBinaryHandler()) {
            size_t n = ringPop(chunk, 512);
            if (n == 0) break;
            _ha->sendAssistAudio(chunk, n);
        }
        _ha->finishAssistAudio();
        _audioFinishedSent = true;
    }
    if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
    _state = VoiceState::PROCESSING;
    _stateEnterMs = millis();
    _statusLine = "Thinking (Home Assistant Assist)...";
    if (_mtx) xSemaphoreGive(_mtx);
    notifyUi(false, false);
}

void VoiceAssistant::cancelSession() {
    if (_ha && _ha->isAssistActive()) {
        _ha->cancelAssistPipeline();
    }
    ringClear();
    _pendingTtsPlay = false;
    _resetWakeModelFlag = true;

    bool arm = (_wakeEnabled && !_dndActive);
    if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
    _state = arm ? VoiceState::ARMED_WAKE_WORD : VoiceState::OFF;
    _statusLine = arm ? "Say \"Okay Nabu\" or tap Mic" : "Tap Mic to speak";
    if (_mtx) xSemaphoreGive(_mtx);

    notifyUi(false, true);
}

void VoiceAssistant::handleAssistEvent(AssistEventType type, const String &text, const String &extra) {
    if (!isOverlayActive()) return;

    switch (type) {
        case AssistEventType::RUN_START:
            break;

        case AssistEventType::VAD_START:
            _speechStarted = true;
            if (_state == VoiceState::LISTENING_COMMAND) {
                if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
                _statusLine = "Hearing you...";
                if (_mtx) xSemaphoreGive(_mtx);
                notifyUi(false, false);
            }
            break;

        case AssistEventType::VAD_END:
            if (_state == VoiceState::LISTENING_COMMAND) {
                finishListeningNow();
            }
            break;

        case AssistEventType::STT_END:
            if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
            _transcript = text;
            if (text.isEmpty()) {
                _statusLine = "Didn't catch any speech";
            } else {
                _statusLine = "Processing command...";
            }
            _state = VoiceState::PROCESSING;
            _stateEnterMs = millis();
            if (_mtx) xSemaphoreGive(_mtx);
            notifyUi(false, false);
            break;

        case AssistEventType::INTENT_END:
            if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
            _responseText = text.isEmpty() ? String("Done.") : text;
            _statusLine = _ttsEnabled ? "Assist replied" : "Done";
            if (!_ttsEnabled) {
                _state = VoiceState::RESULT_HOLD;
                _stateEnterMs = millis();
            }
            if (_mtx) xSemaphoreGive(_mtx);
            notifyUi(false, false);
            break;

        case AssistEventType::TTS_END:
            if (_ttsEnabled && !text.isEmpty()) {
                _pendingTtsUrl  = text;
                _pendingTtsMime = extra;
                _pendingTtsPlay = true;
            }
            break;

        case AssistEventType::RUN_END:
            if (!_pendingTtsPlay && _state != VoiceState::ERROR_HOLD) {
                if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
                if (_transcript.isEmpty() && _responseText.isEmpty()) {
                    _statusLine = "No speech recognized";
                    _responseText = "Try speaking a little closer to the display.";
                } else {
                    _statusLine = "Done";
                }
                _state = VoiceState::RESULT_HOLD;
                _stateEnterMs = millis();
                if (_mtx) xSemaphoreGive(_mtx);
                notifyUi(false, false);
            }
            break;

        case AssistEventType::ERROR:
            if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
            _state = VoiceState::ERROR_HOLD;
            _stateEnterMs = millis();
            _statusLine = extra.isEmpty() ? String("Assist Error") : ("Assist: " + extra);
            _responseText = text;
            if (_mtx) xSemaphoreGive(_mtx);
            if (_hw && _ttsEnabled) _hw->playChime(ChimeType::ERROR_TONE);
            notifyUi(false, false);
            break;
    }
}

void VoiceAssistant::loop() {
    // 1. Handle on-device "Okay Nabu" detection from Core 0
    if (_wakeDetectedFlag) {
        _wakeDetectedFlag = false;
        if (!isOverlayActive() && _wakeEnabled && !_dndActive) {
            startSessionInternal(true);
            return;
        }
    }

    // 2. While listening, stream buffered 16 kHz PCM chunks to Home Assistant over WebSocket (Core 1!)
    if (_state == VoiceState::LISTENING_COMMAND) {
        if (_ha && _ha->hasAssistBinaryHandler()) {
            int16_t chunk[640]; // 40 ms chunks (1280 bytes + 1 handler byte)
            int sentChunks = 0;
            while (sentChunks < 4) {
                size_t n = ringPop(chunk, 640);
                if (n == 0) break;
                _ha->sendAssistAudio(chunk, n);
                sentChunks++;
            }
        }

        if (_localSilenceEndFlag) {
            _localSilenceEndFlag = false;
            finishListeningNow();
            return;
        }

        // Refresh live microphone VU meter bar on the Voice overlay at ~12 FPS
        if (millis() - _lastLevelUiMs >= 85) {
            _lastLevelUiMs = millis();
            notifyUi(false, false);
        }

        // Safety timeout if HA never returned run-start
        if (millis() - _stateEnterMs > 9500) {
            finishListeningNow();
        }
        return;
    }

    // 3. Play downloaded TTS speech response once ready
    if (_pendingTtsPlay) {
        _pendingTtsPlay = false;
        String url = _pendingTtsUrl;
        String mime = _pendingTtsMime;

        if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
        _state = VoiceState::SPEAKING;
        _stateEnterMs = millis();
        _statusLine = "Speaking...";
        if (_mtx) xSemaphoreGive(_mtx);
        notifyUi(false, false);

        if (!playTtsFromUrl(url, mime)) {
            if (_hw && _ttsEnabled) _hw->playChime(ChimeType::DONE);
        }

        if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
        _state = VoiceState::RESULT_HOLD;
        _stateEnterMs = millis();
        _statusLine = "Done";
        if (_mtx) xSemaphoreGive(_mtx);
        notifyUi(false, false);
        return;
    }

    // 4. Timeout safety on PROCESSING
    if (_state == VoiceState::PROCESSING && (millis() - _stateEnterMs > 18000)) {
        if (_mtx) xSemaphoreTake(_mtx, pdMS_TO_TICKS(50));
        _state = VoiceState::ERROR_HOLD;
        _stateEnterMs = millis();
        _statusLine = "Assist timed out";
        _responseText = "Check STT/Whisper & Conversation setup in Home Assistant.";
        if (_mtx) xSemaphoreGive(_mtx);
        notifyUi(false, false);
        return;
    }

    // 5. Auto-dismiss RESULT_HOLD / ERROR_HOLD back to previous screen
    if (_state == VoiceState::RESULT_HOLD && (millis() - _stateEnterMs >= 3200)) {
        cancelSession();
    } else if (_state == VoiceState::ERROR_HOLD && (millis() - _stateEnterMs >= 4500)) {
        cancelSession();
    }
}

bool VoiceAssistant::playTtsFromUrl(const String &url, const String &mimeHint) {
    if (!_ha || !_hw || url.isEmpty()) return false;

    uint8_t *audioBytes = nullptr;
    size_t audioLen = 0;
    String httpMime = mimeHint;
    if (!_ha->downloadTtsAudio(url, &audioBytes, &audioLen, httpMime) || !audioBytes || audioLen < 44) {
        if (audioBytes) free(audioBytes);
        return false;
    }

    bool played = false;
    if (audioLen >= 12 && memcmp(audioBytes, "RIFF", 4) == 0 && memcmp(audioBytes + 8, "WAVE", 4) == 0) {
        played = decodeAndPlayWav(audioBytes, audioLen);
    } else if (httpMime.indexOf("mpeg") >= 0 || httpMime.indexOf("mp3") >= 0 ||
               url.endsWith(".mp3") ||
               (audioLen >= 3 && memcmp(audioBytes, "ID3", 3) == 0) ||
               (audioLen >= 2 && audioBytes[0] == 0xFF && (audioBytes[1] & 0xE0) == 0xE0)) {
        played = decodeAndPlayMp3(audioBytes, audioLen);
    } else {
        Serial.printf("[voice] Unsupported TTS format (%s, %u B)\n", httpMime.c_str(), (unsigned)audioLen);
    }

    free(audioBytes);
    return played;
}

bool VoiceAssistant::decodeAndPlayWav(const uint8_t *data, size_t len) {
    uint32_t sampleRate = 16000;
    uint16_t numChannels = 1;
    uint16_t bitsPerSample = 16;
    uint16_t audioFormat = 1;
    const uint8_t *pcmPtr = nullptr;
    size_t pcmBytes = 0;

    size_t pos = 12;
    while (pos + 8 <= len) {
        uint32_t chunkSize = (uint32_t)data[pos + 4] |
                             ((uint32_t)data[pos + 5] << 8) |
                             ((uint32_t)data[pos + 6] << 16) |
                             ((uint32_t)data[pos + 7] << 24);
        const uint8_t *body = data + pos + 8;
        size_t avail = len - (pos + 8);
        size_t safeSize = min((size_t)chunkSize, avail);

        if (memcmp(data + pos, "fmt ", 4) == 0 && safeSize >= 16) {
            audioFormat   = (uint16_t)(body[0] | (body[1] << 8));
            numChannels   = (uint16_t)(body[2] | (body[3] << 8));
            sampleRate    = (uint32_t)body[4] | ((uint32_t)body[5] << 8) |
                            ((uint32_t)body[6] << 16) | ((uint32_t)body[7] << 24);
            bitsPerSample = (uint16_t)(body[14] | (body[15] << 8));
        } else if (memcmp(data + pos, "data", 4) == 0) {
            pcmPtr = body;
            pcmBytes = safeSize;
            break;
        }
        pos += 8 + chunkSize + (chunkSize & 1);
    }

    if (!pcmPtr || pcmBytes < 2 || audioFormat != 1 || bitsPerSample != 16 || numChannels == 0) {
        Serial.println("[voice] Unsupported WAV header");
        return false;
    }

    if (numChannels == 1) {
        return _hw->playMonoPcm16(reinterpret_cast<const int16_t *>(pcmPtr),
                                  pcmBytes / sizeof(int16_t), sampleRate, 1.4f);
    }

    // Downmix stereo WAV to mono
    size_t frames = pcmBytes / (numChannels * sizeof(int16_t));
    int16_t *mono = (int16_t *)ps_malloc(frames * sizeof(int16_t));
    if (!mono) return false;
    const int16_t *src = reinterpret_cast<const int16_t *>(pcmPtr);
    for (size_t i = 0; i < frames; i++) {
        mono[i] = (int16_t)(((int32_t)src[i * numChannels] + (int32_t)src[i * numChannels + 1]) / 2);
    }
    bool ok = _hw->playMonoPcm16(mono, frames, sampleRate, 1.4f);
    free(mono);
    return ok;
}

bool VoiceAssistant::decodeAndPlayMp3(const uint8_t *data, size_t len) {
#ifdef HAS_MICRO_WAKE_WORD
    mp3dec_t *dec = (mp3dec_t *)ps_malloc(sizeof(mp3dec_t));
    if (!dec) dec = (mp3dec_t *)malloc(sizeof(mp3dec_t));
    if (!dec) return false;
    mp3dec_init(dec);

    int16_t *framePcm = (int16_t *)malloc(MINIMP3_MAX_SAMPLES_PER_FRAME * sizeof(int16_t));
    size_t outCap = 16000 * 6; // start at 6s, grows in PSRAM up to ~35s
    int16_t *monoOut = (int16_t *)ps_malloc(outCap * sizeof(int16_t));
    if (!framePcm || !monoOut) {
        if (framePcm) free(framePcm);
        if (monoOut) free(monoOut);
        free(dec);
        return false;
    }

    size_t outSamples = 0;
    uint32_t sampleRate = 24000;
    size_t offset = 0;

    while (offset < len) {
        mp3dec_frame_info_t info{};
        int samples = mp3dec_decode_frame(dec, data + offset, (int)min(len - offset, (size_t)65536), framePcm, &info);
        if (info.frame_bytes <= 0) break;
        offset += (size_t)info.frame_bytes;

        if (samples > 0 && info.channels > 0) {
            if (info.hz > 0) sampleRate = (uint32_t)info.hz;
            if (outSamples + (size_t)samples > outCap) {
                size_t newCap = outCap * 2;
                if (newCap > 900000) break;
                int16_t *nb = (int16_t *)ps_realloc(monoOut, newCap * sizeof(int16_t));
                if (!nb) break;
                monoOut = nb;
                outCap = newCap;
            }
            if (info.channels == 1) {
                memcpy(monoOut + outSamples, framePcm, (size_t)samples * sizeof(int16_t));
            } else {
                for (int i = 0; i < samples; i++) {
                    monoOut[outSamples + (size_t)i] =
                        (int16_t)(((int32_t)framePcm[i * 2] + (int32_t)framePcm[i * 2 + 1]) / 2);
                }
            }
            outSamples += (size_t)samples;
        }
    }

    free(framePcm);
    free(dec);

    bool ok = false;
    if (outSamples > 0) {
        Serial.printf("[voice] Decoded MP3 TTS: %u samples @ %u Hz\n", (unsigned)outSamples, (unsigned)sampleRate);
        ok = _hw->playMonoPcm16(monoOut, outSamples, sampleRate, 1.4f);
    }
    free(monoOut);
    return ok;
#else
    (void)data;
    (void)len;
    return false;
#endif
}
