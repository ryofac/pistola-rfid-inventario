#include <Arduino.h>
#include <SPI.h>

// Lib do sensor RFID
#include <MFRC522.h>

// Lib Bluetooth BLE
#include <NimBLEDevice.h>

// Lib da Telinha
#include "Adafruit_SSD1306.h"

#define SS_PIN 5
#define RST_PIN 0

#define CHANGE_MODE_BUTTON_PIN -1
#define INTERNAL_LED 2
#define BUZZER_PIN 16

MFRC522 rfid(SS_PIN, RST_PIN);
MFRC522::MIFARE_Key key;

#define SERVICE_UAUID "0f08d04a-5339-412d-96e9-b29af79c6af7"
#define CHARACTERISTIC_UUID_UID "beb5483e-36e1-4688-b7f5-ea07361b26a8"

BLEServer *bleServer = NULL;

// Característica UAUID das Tags
BLECharacteristic *bleCaracteristicUID = NULL;

enum STATE
{
  CONNECTING_DEVICE,
  SCANNING,
};

STATE actual_state = CONNECTING_DEVICE;

Adafruit_SSD1306 display(128, 64, &Wire, -1);

void updateDisplay(String line1, String line2 = "")
{
  display.clearDisplay();
  display.setTextColor(WHITE);
  display.setTextSize(1);

  display.setCursor(0, 0);
  display.println(line1);

  if (line2 != "")
  {
    display.setCursor(0, 12);
    display.println(line2);
  }

  display.display();
}

class UIDServerCallbacks : public NimBLEServerCallbacks
{

  void onConnect(NimBLEServer *pServer, NimBLEConnInfo &connInfo) override
  {
    actual_state = SCANNING;
    Serial.println("Dispositivo conectado!");
    updateDisplay("Dispositivo conectado!", "Aguardando leitura de TAG");
  }

  void onDisconnect(NimBLEServer *pServer, NimBLEConnInfo &connInfo, int reason) override
  {
    actual_state = CONNECTING_DEVICE;
    Serial.println("Dispositivo Desconectado!");
    updateDisplay("Dispositivo desconectado!", "Aguardando outro dispositivo");
    pServer->getAdvertising()->start();
  }
};

// Função auxiliar para imprimir o UID
void printUID(byte *buffer, byte bufferSize)
{
  for (byte i = 0; i < bufferSize; i++)
  {
    Serial.print(buffer[i] < 0x10 ? " 0" : " ");
    Serial.print(buffer[i], HEX);
  }
}

void setup_rfid()
{
  rfid.PCD_Init();
  if (!rfid.PCD_PerformSelfTest())
  {
    Serial.println("AutoTeste Falhou!");
  }
}

void beep(uint16_t duration)
{
  tone(BUZZER_PIN, 440, duration / 2);
  tone(BUZZER_PIN, 455, duration / 2);
}

void setup_bluetooth()
{
  NimBLEDevice::init("RFID_Reader");

  bleServer = NimBLEDevice::createServer();
  bleServer->setCallbacks(new UIDServerCallbacks());
  BLEService *uuidService = new NimBLEService(SERVICE_UAUID);

  // Característica de UID: READ, NOTIFY
  bleCaracteristicUID = uuidService->createCharacteristic(CHARACTERISTIC_UUID_UID,
                                                          NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);

  // 5. Adiciona o descritor 2902 (CCCD) de forma correta (CORRIGIDO)
  bleCaracteristicUID->createDescriptor(
      "2902", // UUID do descritor CCCD
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE);

  // Inicia o serviço UAUID das TAGS
  uuidService->start();

  // 7. Inicia o Advertising (anúncio)
  NimBLEAdvertising *pAdvertising = NimBLEDevice::getAdvertising();
  pAdvertising->setName("F-RID");
  pAdvertising->addServiceUUID(SERVICE_UAUID);
  pAdvertising->start();
  Serial.println("Serviço publicado! Aguardando cliente...");
}

void setup()
{
  Serial.begin(115200);
  SPI.begin();
  setup_rfid();
  setup_bluetooth();
  pinMode(INTERNAL_LED, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  Serial.println("Olá mundo!");
  Serial.printf("Status: %d\n", actual_state);
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(0, 0);
  display.println("Olá mundo!");
  display.display();
}

/**
 * Helper function to convert RFID UID byte array to a printable String.
 */
String getUIDString(byte *uidBytes, byte size)
{
  String uidString = "";
  for (byte i = 0; i < size; i++)
  {
    if (uidBytes[i] < 0x10)
    {
      uidString += "0"; // Adiciona zero à esquerda para valores < 16
    }
    uidString += String(uidBytes[i], HEX);
    if (i < size - 1)
    {
      uidString += ":";
    }
  }
  uidString.toUpperCase();
  return uidString;
}

void handle_scanning_loop()
{

  // 2. Tenta ler um novo cartão
  if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial())
  {

    // Converte o UID para uma String
    String currentUID = getUIDString(rfid.uid.uidByte, rfid.uid.size);

    Serial.print("Cartão detectado. UID: ");
    Serial.println(currentUID);

    // 3. Envia a notificação via BLE
    bleCaracteristicUID->setValue(currentUID.c_str()); // Envia o valor para a característica
    bleCaracteristicUID->notify();                     // Envia a notificação

    Serial.println("Notificação BLE enviada!");

    beep(500);
    digitalWrite(INTERNAL_LED, LOW);

    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
  }
  else
  {
    // Se nenhum cartão for lido, liga o LED
    digitalWrite(INTERNAL_LED, HIGH);
  }
}

void handle_connecting_device_loop()
{
  // Nenhum processamento no loop, somente blink do led interno
  digitalWrite(INTERNAL_LED, LOW);
  delay(1500);
  digitalWrite(INTERNAL_LED, HIGH);
  delay(1500);
  Serial.printf("Status: %d\n", actual_state);
}

void loop()
{
  switch (actual_state)
  {
  case CONNECTING_DEVICE:
    handle_connecting_device_loop();
    break;
  case SCANNING:
    handle_scanning_loop();
    break;
  }
}
