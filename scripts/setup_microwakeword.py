"""
PlatformIO pre-build script that fetches and configures pinned dependencies for
on-device 'Okay Nabu' microWakeWord detection and MP3/WAV TTS playback on ESP32-S3:
  - espressif/esp-nn (v1.6.0, ESP32-S3 SIMD vector acceleration)
  - espressif/esp-tflite-micro (v1.4.4, streaming MicroInterpreter + resource variables)
  - esphome/esp-micro-speech-features (v1.2.3, 40-band log-mel frontend)
  - esphome/micro-wake-word-models (v2/okay_nabu.tflite -> C header)
  - lieff/minimp3 (single-header public-domain MP3 decoder for HA TTS responses)
"""

import io
import json
import os
import shutil
import urllib.request
import zipfile

Import("env")

LIBDEPS_DIR = os.path.join(env.subst("$PROJECT_LIBDEPS_DIR"), env.subst("$PIOENV"))
os.makedirs(LIBDEPS_DIR, exist_ok=True)

URLS = {
    "esp_nn": "https://components-file.espressif.com/components/espressif/esp-nn/1.6.0/espressif__esp-nn-v1.6.0.zip",
    "tflm": "https://components-file.espressif.com/components/espressif/esp-tflite-micro/1.4.4/espressif__esp-tflite-micro-v1.4.4.zip",
    "features": "https://components-file.espressif.com/components/esphome/esp-micro-speech-features/1.2.3/esphome__esp-micro-speech-features-v1.2.3.zip",
    "okay_nabu": "https://raw.githubusercontent.com/esphome/micro-wake-word-models/main/models/v2/okay_nabu.tflite",
    "minimp3": "https://raw.githubusercontent.com/lieff/minimp3/master/minimp3.h",
}


def download_bytes(url: str) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": "esp32-ha-display-pio/1.0"})
    with urllib.request.urlopen(req, timeout=45) as resp:
        return resp.read()


def ensure_esp_nn():
    dst = os.path.join(LIBDEPS_DIR, "esp-nn")
    marker = os.path.join(dst, ".pio_ready_v1_6_0")
    if os.path.isfile(marker):
        return
    print("[microwakeword] Downloading espressif/esp-nn v1.6.0 ...")
    if os.path.isdir(dst):
        shutil.rmtree(dst)
    os.makedirs(dst, exist_ok=True)
    with zipfile.ZipFile(io.BytesIO(download_bytes(URLS["esp_nn"]))) as zf:
        zf.extractall(dst)

    # Exact source filter matching esp-nn CMakeLists.txt for ESP32-S3
    src_filter = [
        "-<*>",
        "+<src/activation_functions/esp_nn_relu_ansi.c>",
        "+<src/activation_functions/esp_nn_hard_swish_ansi.c>",
        "+<src/common/esp_nn_mean_ansi.c>",
        "+<src/basic_math/esp_nn_add_ansi.c>",
        "+<src/basic_math/esp_nn_mul_ansi.c>",
        "+<src/convolution/esp_nn_conv_ansi.c>",
        "+<src/convolution/esp_nn_conv_opt.c>",
        "+<src/convolution/esp_nn_depthwise_conv_ansi.c>",
        "+<src/convolution/esp_nn_depthwise_conv_opt.c>",
        "+<src/fully_connected/esp_nn_fully_connected_ansi.c>",
        "+<src/softmax/esp_nn_softmax_ansi.c>",
        "+<src/softmax/esp_nn_softmax_opt.c>",
        "+<src/logistic/esp_nn_logistic_ansi.c>",
        "+<src/pooling/esp_nn_avg_pool_ansi.c>",
        "+<src/pooling/esp_nn_max_pool_ansi.c>",
        "+<src/common/esp_nn_multicore.c>",
        "+<src/fully_connected/esp_nn_fc_mt.c>",
        "+<src/convolution/esp_nn_conv_mt_split.c>",
        "+<src/basic_math/esp_nn_mul_mt.c>",
        "+<src/fully_connected/esp_nn_fc_batch_conv.c>",
        "+<src/**/*_esp32s3.c>",
        "+<src/**/*_esp32s3.S>",
    ]
    lib_json = {
        "name": "esp-nn",
        "version": "1.6.0",
        "build": {
            "srcDir": ".",
            "includeDir": "include",
            "flags": [
                "-Iinclude",
                "-Isrc/common",
                "-O2",
                "-mlongcalls",
                "-fno-unroll-loops",
                "-Wno-unused-function",
                "-DCONFIG_IDF_TARGET_ESP32S3=1",
                "-DARCH_ESP32_S3=1",
            ],
            "srcFilter": src_filter,
        },
    }
    with open(os.path.join(dst, "library.json"), "w", encoding="utf-8") as f:
        json.dump(lib_json, f, indent=2)
    with open(marker, "w", encoding="utf-8") as f:
        f.write("ok\n")


def ensure_tflm():
    dst = os.path.join(LIBDEPS_DIR, "esp-tflite-micro")
    marker = os.path.join(dst, ".pio_ready_v1_4_4_b")
    if os.path.isfile(marker):
        return
    if not os.path.isdir(os.path.join(dst, "tensorflow")):
        print("[microwakeword] Downloading espressif/esp-tflite-micro v1.4.4 ...")
        if os.path.isdir(dst):
            shutil.rmtree(dst)
        os.makedirs(dst, exist_ok=True)
        with zipfile.ZipFile(io.BytesIO(download_bytes(URLS["tflm"]))) as zf:
            zf.extractall(dst)

    # Remove reference files replaced by esp/ and esp_nn/ implementations (matching CMakeLists.txt)
    replaced = [
        "tensorflow/lite/micro/micro_time.cc",
    ]
    esp_nn_replaced = [
        "add", "batch_matmul", "conv", "depthwise_conv", "fully_connected",
        "hard_swish", "logistic", "quantize", "mul", "pad", "pooling",
        "reduce", "softmax", "transpose",
    ]
    for k in esp_nn_replaced:
        replaced.append(f"tensorflow/lite/micro/kernels/{k}.cc")

    for rel in replaced:
        p = os.path.join(dst, rel)
        if os.path.isfile(p):
            os.remove(p)

    src_filter = [
        "-<*>",
        "+<tensorflow/lite/micro/*.cc>",
        "+<tensorflow/lite/micro/esp/micro_time.cc>",
        "+<tensorflow/lite/micro/kernels/*.c>",
        "+<tensorflow/lite/micro/kernels/*.cc>",
        "+<tensorflow/lite/micro/kernels/esp_nn/*.cc>",
        "+<tensorflow/lite/micro/kernels/internal/common.cc>",
        "+<tensorflow/lite/micro/kernels/internal/portable_tensor_utils.cc>",
        "+<tensorflow/lite/micro/kernels/internal/quantization_util.cc>",
        "+<tensorflow/lite/micro/kernels/internal/tensor_ctypes.cc>",
        "+<tensorflow/lite/micro/memory_planner/greedy_memory_planner.cc>",
        "+<tensorflow/lite/micro/memory_planner/linear_memory_planner.cc>",
        "+<tensorflow/lite/micro/arena_allocator/non_persistent_arena_buffer_allocator.cc>",
        "+<tensorflow/lite/micro/arena_allocator/persistent_arena_buffer_allocator.cc>",
        "+<tensorflow/lite/micro/arena_allocator/recording_single_arena_buffer_allocator.cc>",
        "+<tensorflow/lite/micro/arena_allocator/single_arena_buffer_allocator.cc>",
        "-<**/*test*>",
    ]

    lib_json = {
        "name": "esp-tflite-micro",
        "version": "1.4.4",
        "dependencies": [{"name": "esp-nn"}],
        "build": {
            "srcDir": ".",
            "includeDir": ".",
            "extraScript": "extra_inc.py",
            "flags": [
                "-O2",
                "-DESP_NN",
                "-DTF_LITE_STATIC_MEMORY",
                "-DTF_LITE_DISABLE_X86_NEON",
                "-DFLATBUFFERS_LOCALE_INDEPENDENT=0",
                "-Wno-unused-parameter",
                "-Wno-missing-field-initializers",
                "-Wno-sign-compare",
                "-Wno-double-promotion",
                "-Wno-type-limits",
                "-Wno-nonnull",
                "-Wno-maybe-uninitialized",
            ],
            "srcFilter": src_filter,
        },
    }
    with open(os.path.join(dst, "library.json"), "w", encoding="utf-8") as f:
        json.dump(lib_json, f, indent=2)

    with open(os.path.join(dst, "extra_inc.py"), "w", encoding="utf-8") as f:
        f.write(
            'Import("env")\n'
            'import os\n'
            'd = Dir(".").srcnode().abspath\n'
            'inc = [d, os.path.join(d, "third_party", "flatbuffers", "include"), os.path.join(d, "third_party", "kissfft")]\n'
            'env.Append(CPPPATH=inc, CPPDEFINES=["TF_LITE_STATIC_MEMORY", ("FLATBUFFERS_LOCALE_INDEPENDENT", 0)])\n'
            'if "projenv" in globals():\n'
            '    projenv.Append(CPPPATH=inc, CPPDEFINES=["TF_LITE_STATIC_MEMORY", ("FLATBUFFERS_LOCALE_INDEPENDENT", 0)])\n'
        )

    with open(marker, "w", encoding="utf-8") as f:
        f.write("ok\n")


def ensure_speech_features():
    dst = os.path.join(LIBDEPS_DIR, "esp-micro-speech-features")
    marker = os.path.join(dst, ".pio_ready_v1_2_3")
    if os.path.isfile(marker):
        return
    print("[microwakeword] Downloading esphome/esp-micro-speech-features v1.2.3 ...")
    if os.path.isdir(dst):
        shutil.rmtree(dst)
    os.makedirs(dst, exist_ok=True)
    with zipfile.ZipFile(io.BytesIO(download_bytes(URLS["features"]))) as zf:
        zf.extractall(dst)
    with open(marker, "w", encoding="utf-8") as f:
        f.write("ok\n")


def ensure_model_and_minimp3():
    dst = os.path.join(LIBDEPS_DIR, "voice_assets")
    inc_dir = os.path.join(dst, "include")
    marker = os.path.join(dst, ".pio_ready_v2")
    if os.path.isfile(marker):
        return
    print("[microwakeword] Downloading 'Okay Nabu' v2 TFLite model & minimp3.h ...")
    os.makedirs(inc_dir, exist_ok=True)

    tflite_bytes = download_bytes(URLS["okay_nabu"])
    hex_lines = []
    for i in range(0, len(tflite_bytes), 16):
        chunk = tflite_bytes[i : i + 16]
        hex_lines.append("    " + ", ".join(f"0x{b:02x}" for b in chunk))

    header_text = (
        "#pragma once\n"
        "#include <cstddef>\n"
        "#include <cstdint>\n\n"
        "// Official Open Home Foundation / ESPHome microWakeWord v2 'Okay Nabu' model\n"
        "// Author: Kevin Ahrendt (Apache-2.0)\n"
        f"alignas(16) static const uint8_t g_okay_nabu_tflite[{len(tflite_bytes)}] = {{\n"
        + ",\n".join(hex_lines)
        + "\n};\n"
        f"static constexpr size_t g_okay_nabu_tflite_len = {len(tflite_bytes)};\n"
    )
    with open(os.path.join(inc_dir, "okay_nabu_model.h"), "w", encoding="utf-8") as f:
        f.write(header_text)

    mp3_bytes = download_bytes(URLS["minimp3"])
    with open(os.path.join(inc_dir, "minimp3.h"), "wb") as f:
        f.write(mp3_bytes)

    lib_json = {
        "name": "voice_assets",
        "version": "2.0.0",
        "build": {"includeDir": "include"},
    }
    with open(os.path.join(dst, "library.json"), "w", encoding="utf-8") as f:
        json.dump(lib_json, f, indent=2)

    with open(marker, "w", encoding="utf-8") as f:
        f.write("ok\n")


ensure_esp_nn()
ensure_tflm()
ensure_speech_features()
ensure_model_and_minimp3()

# Ensure global project include path also sees flatbuffers + tflm + voice_assets headers
tflm_root = os.path.join(LIBDEPS_DIR, "esp-tflite-micro")
feat_inc = os.path.join(LIBDEPS_DIR, "esp-micro-speech-features", "include")
assets_inc = os.path.join(LIBDEPS_DIR, "voice_assets", "include")
env.Append(
    CPPPATH=[
        tflm_root,
        os.path.join(tflm_root, "third_party", "flatbuffers", "include"),
        os.path.join(tflm_root, "third_party", "kissfft"),
        feat_inc,
        assets_inc,
    ],
    CPPDEFINES=[
        "TF_LITE_STATIC_MEMORY",
        ("FLATBUFFERS_LOCALE_INDEPENDENT", 0),
        "HAS_MICRO_WAKE_WORD",
    ],
)
