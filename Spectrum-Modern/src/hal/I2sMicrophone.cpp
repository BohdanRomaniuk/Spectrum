#include "I2sMicrophone.h"

#if defined(ARDUINO_ARCH_ESP32)

#include <Arduino.h>
#include <string.h>

#include "esp_idf_version.h"

#if ESP_IDF_VERSION_MAJOR >= 5
#include "driver/i2s_std.h"
#define SPECTRUM_I2S_STD_DRIVER 1
#else
#include "driver/i2s.h"
#include "esp_intr_alloc.h"
#define SPECTRUM_I2S_STD_DRIVER 0
#endif

namespace spectrum {

namespace {

// Four DMA buffers of 256 frames: 46 ms of audio can queue up while the
// analysis task is busy, and each buffer holds exactly one analysis hop.
const int kDmaBuffers = 4;
const int kDmaFrames = 256;
const size_t kBytesPerFrame = 2 * sizeof(int32_t);

#if SPECTRUM_I2S_STD_DRIVER
i2s_chan_handle_t gRxChannel = nullptr;
#endif

}  // namespace

bool I2sMicrophone::begin(int sckPin, int wsPin, int sdPin, uint32_t sampleRate) {
  end();
#if SPECTRUM_I2S_STD_DRIVER
  // Structures are zeroed and filled field by field: the helper macros use
  // designated initialisers whose member lists differ between IDF releases.
  i2s_chan_config_t channel;
  memset(&channel, 0, sizeof(channel));
  channel.id = I2S_NUM_0;
  channel.role = I2S_ROLE_MASTER;
  channel.dma_desc_num = kDmaBuffers;
  channel.dma_frame_num = kDmaFrames;
  if (i2s_new_channel(&channel, nullptr, &gRxChannel) != ESP_OK) {
    gRxChannel = nullptr;
    return false;
  }

  i2s_std_config_t config;
  memset(&config, 0, sizeof(config));
  config.clk_cfg.sample_rate_hz = sampleRate;
  config.clk_cfg.clk_src = I2S_CLK_SRC_DEFAULT;
  config.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  config.slot_cfg.data_bit_width = I2S_DATA_BIT_WIDTH_32BIT;
  config.slot_cfg.slot_bit_width = I2S_SLOT_BIT_WIDTH_32BIT;
  config.slot_cfg.slot_mode = I2S_SLOT_MODE_STEREO;
  config.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
  config.slot_cfg.ws_width = 32;
  config.slot_cfg.ws_pol = false;
  config.slot_cfg.bit_shift = true;  // Philips: data starts one clock after WS changes
#if SOC_I2S_HW_VERSION_1
  config.slot_cfg.msb_right = false;
#else
  config.slot_cfg.left_align = true;
  config.slot_cfg.big_endian = false;
  config.slot_cfg.bit_order_lsb = false;
#endif
  config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  config.gpio_cfg.bclk = static_cast<gpio_num_t>(sckPin);
  config.gpio_cfg.ws = static_cast<gpio_num_t>(wsPin);
  config.gpio_cfg.dout = I2S_GPIO_UNUSED;
  config.gpio_cfg.din = static_cast<gpio_num_t>(sdPin);

  if (i2s_channel_init_std_mode(gRxChannel, &config) != ESP_OK || i2s_channel_enable(gRxChannel) != ESP_OK) {
    i2s_del_channel(gRxChannel);
    gRxChannel = nullptr;
    return false;
  }
#else
  i2s_config_t config;
  memset(&config, 0, sizeof(config));
  config.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_RX);
  config.sample_rate = sampleRate;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  config.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  config.dma_buf_count = kDmaBuffers;
  config.dma_buf_len = kDmaFrames;
  config.use_apll = false;
  config.tx_desc_auto_clear = false;
  config.fixed_mclk = 0;
  config.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  config.bits_per_chan = I2S_BITS_PER_CHAN_DEFAULT;
  if (i2s_driver_install(I2S_NUM_0, &config, 0, nullptr) != ESP_OK) return false;

  i2s_pin_config_t pins;
  memset(&pins, 0, sizeof(pins));
  pins.mck_io_num = I2S_PIN_NO_CHANGE;  // left at 0 it would drive MCLK onto GPIO0
  pins.bck_io_num = sckPin;
  pins.ws_io_num = wsPin;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num = sdPin;
  if (i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK) {
    i2s_driver_uninstall(I2S_NUM_0);
    return false;
  }
  i2s_zero_dma_buffer(I2S_NUM_0);
#endif
  ready_ = true;
  return true;
}

void I2sMicrophone::end() {
  if (!ready_) return;
#if SPECTRUM_I2S_STD_DRIVER
  i2s_channel_disable(gRxChannel);
  i2s_del_channel(gRxChannel);
  gRxChannel = nullptr;
#else
  i2s_driver_uninstall(I2S_NUM_0);
#endif
  ready_ = false;
}

size_t I2sMicrophone::read(int32_t* buffer, size_t frames, uint32_t timeoutMs) {
  if (!ready_ || buffer == nullptr || frames == 0) return 0;
  size_t bytes = 0;
#if SPECTRUM_I2S_STD_DRIVER
  // A timeout still reports the bytes that did arrive.
  i2s_channel_read(gRxChannel, buffer, frames * kBytesPerFrame, &bytes, timeoutMs);
#else
  i2s_read(I2S_NUM_0, buffer, frames * kBytesPerFrame, &bytes, pdMS_TO_TICKS(timeoutMs));
#endif
  return bytes / kBytesPerFrame;
}

}  // namespace spectrum

#endif  // ARDUINO_ARCH_ESP32
