#include <WiFi.h>
#include <WiFiClient.h>
#include "driver/i2s.h"

#define I2S_WS  15
#define I2S_SD  4
#define I2S_SCK 2

#define I2S_DOUT 26
#define I2S_BCLK 27
#define I2S_LRC 14

#define BUTTON_PIN 33

#define I2S_SAMPLE_RATE 16000
#define I2S_SAMPLE_BITS 16
#define I2S_PORT_IN I2S_NUM_0
#define I2S_PORT_OUT I2S_NUM_1

#define isWifiConnectedPin 25
#define isAudioRecording 32


WiFiClient client;

const char* ssid = "LAPTOP-VGHIO57B 2365";
const char* password = "sizo1221";
const char* host = "192.168.227.217";
const int port = 3000;

bool isRecording = false;

void I2SAudioRecord_dataScale(uint8_t *d_buff, uint8_t *s_buff, uint32_t len) {
  uint32_t j = 0;
  uint32_t dac_value = 0;
  for (int i = 0; i < len; i += 2) {
    dac_value = ((((uint16_t)(s_buff[i + 1] & 0xf) << 8) | ((s_buff[i + 0]))));
    d_buff[j++] = 0;
    d_buff[j++] = dac_value * 256 / 2048;
  }
}

void setupWiFi() {
  Serial.print("Connecting to WiFi...");
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.print(".");
  }

  Serial.println("\n✅ WiFi connected.");
}

void setupMicI2S() {
  i2s_config_t i2s_config = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = I2S_SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_I2S,
    .intr_alloc_flags = 0,
    .dma_buf_count = 8,
    .dma_buf_len = 1024,
    .use_apll = 0,
    .tx_desc_auto_clear = false,
    .fixed_mclk = 0
  };

  i2s_pin_config_t pin_config = {
    .bck_io_num = I2S_SCK,
    .ws_io_num = I2S_WS,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = I2S_SD
  };

  i2s_driver_install(I2S_PORT_IN, &i2s_config, 0, NULL);
  i2s_set_pin(I2S_PORT_IN, &pin_config);
}

void setupSpeakerI2S() {
  i2s_config_t i2s_config_out = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate = I2S_SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_I2S,
    .intr_alloc_flags = 0,
    .dma_buf_count = 8,
    .dma_buf_len = 1024,
    .use_apll = 0,
    .tx_desc_auto_clear = true,
    .fixed_mclk = 0
  };

  i2s_pin_config_t pin_config_out = {
    .bck_io_num = I2S_BCLK,
    .ws_io_num = I2S_LRC,
    .data_out_num = I2S_DOUT,
    .data_in_num = I2S_PIN_NO_CHANGE
  };

  i2s_driver_install(I2S_PORT_OUT, &i2s_config_out, 0, NULL);
  i2s_set_pin(I2S_PORT_OUT, &pin_config_out);
}

void startRecording() {
  if (!client.connect(host, port)) {
    Serial.println("❌ Failed to connect to server.");
    return;
  }

  Serial.println("🎙️ Connected and recording...");
  setupMicI2S();
  isRecording = true;
  digitalWrite(isAudioRecording, HIGH);
}

void stopMic() {
  i2s_driver_uninstall(I2S_PORT_IN);
  digitalWrite(isAudioRecording, LOW);
  Serial.println("🛑 Mic recording stopped.");
}

void stopClient() {
  client.stop();
  Serial.println("🔌 Client disconnected.");
}


void receiveAndPlay() {
  setupSpeakerI2S();
  Serial.println("⏳ Waiting for server to say READY_TO_STREAM...");

  String line = "";
  while (client.connected()) {
    if (client.available()) {
      char c = client.read();
      if (c == '\n') break; 
      line += c;
    }
  }

  if (line == "READY_TO_STREAM") {
    Serial.println("📥 Got READY_TO_STREAM from server");
  } else {
    Serial.println("⚠️ Unexpected server message: " + line);
    return;
  }

  digitalWrite(isWifiConnectedPin, HIGH);
  Serial.println("🔊 Receiving and playing audio...");

  uint8_t buffer[1024];
  unsigned long lastReceived = millis();
  const int timeout = 3000;

  while (client.connected() && (millis() - lastReceived <= timeout)) {
    int len = client.read(buffer, sizeof(buffer));
    if (len > 0) {
      lastReceived = millis();
      size_t bytes_written;
      i2s_write(I2S_PORT_OUT, buffer, len, &bytes_written, portMAX_DELAY);
    } else {
      delay(10);
    }
  }

  Serial.println("⏹️ Done playing.");
  digitalWrite(isWifiConnectedPin, LOW);
  i2s_driver_uninstall(I2S_PORT_OUT);
  client.stop();
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  pinMode(BUTTON_PIN, INPUT_PULLDOWN);
  pinMode(isWifiConnectedPin, OUTPUT);
  digitalWrite(isWifiConnectedPin, LOW);
  pinMode(isAudioRecording, OUTPUT);
  digitalWrite(isAudioRecording, LOW);
  setupWiFi();
}

void loop() {
  int buttonState = digitalRead(BUTTON_PIN);

  if (buttonState == HIGH && !isRecording) {
    startRecording();
  }

  if (isRecording && buttonState == HIGH) {
    uint8_t raw_buff[1024];
    uint8_t scaled_buff[1024];
    size_t bytesRead;

    i2s_read(I2S_PORT_IN, raw_buff, sizeof(raw_buff), &bytesRead, portMAX_DELAY);
    I2SAudioRecord_dataScale(scaled_buff, raw_buff, bytesRead);
    client.write(scaled_buff, bytesRead);
  }

  if (isRecording && buttonState == LOW) {
    client.write("END\n");
    isRecording = false;
    stopMic();
    receiveAndPlay();
    stopClient(); // 
  }

  delay(10);
}