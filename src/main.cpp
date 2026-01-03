#include <Arduino.h>
#include <EEPROM.h>
#include "BluetoothSerial.h"
#include <Update.h> 

#define FW_VERSION "0"

#define ADR_SURE_5LT   0   // unsigned long → 4 byte
#define ADR_SURE_19LT  4
unsigned long sureRole3_5lt;
unsigned long sureRole3_19lt;

BluetoothSerial SerialBT;

String btState = "";
String btPass;
String btGelen;

// ===== OTA DEĞİŞKENLERİ =====
bool otaMode = false;
size_t otaTotalSize = 0;
size_t otaWritten = 0;

// int depoust = 4;
// int depoalt = 17;
// int alcak   = 18;

int vitamin = 2;      // C Vitamini
int depoust = 18;     // depo üst
int depoalt = 17;     // depo alt
int alcak   = 4;      // alçak basınç

int r1 = 32;
int r2 = 33;
int r3 = 25;
int r4 = 26;

unsigned long sure5lt  = 14100;
unsigned long sure19lt = 56000;

unsigned long depoDolduZaman = 0;
bool depoDolduFlag = false;

unsigned long otaLastDataTime = 0;
#define OTA_TIMEOUT 5000  // 5 saniye

unsigned long role3BaslangicZamani = 0;
bool role3Calisiyor = false;

int  alcak_d;
long depoust_d;
long depoalt_d = 0;
int  dolum_d = 0;
int  uretim_d = 0;
int  Aktif_Pasif = 1;

enum DolumDurumu {
  DURUM_BOS,
  DURUM_ON_HAZIRLIK_5LT,
  DURUM_DOLDURULUYOR_5LT,
  DURUM_ON_HAZIRLIK_19LT,
  DURUM_DOLDURULUYOR_19LT
};

DolumDurumu anlikDolumDurumu = DURUM_BOS;
unsigned long dolumBaslangicZamani;

#define EEPROM_SIZE 512
const int OLCUM_PENCERESI_MS = 20;
const int TEKRAR = 5;

String state = "";
String pass_giris;
String gelen;

int    seviyeOkuPullupPencere(int pin);
void   depodolum();
void   dolumKontrolunuYap();
void   usb_kontrol();
void   bt_kontrol();
void   durum_gonder();
String cihazHazirMiKontrolEt();
void   eeprom_yaz(int adres, String veri);
String eeprom_oku(int adres);
void   su_verme_5lt();
void   su_verme_19lt();
void   cevapYaz(String s);
void sureleriEEPROMdanYukle();
void role3SureGuncelle_5lt(unsigned long ms);
void role3SureGuncelle_19lt(unsigned long ms);
void role3StateHandler();

void setup()
{
  Serial.begin(9600);
  Serial.setRxBufferSize(8192);
  SerialBT.begin("AQUA_ATM");
  EEPROM.begin(EEPROM_SIZE);

  disableCore0WDT();
  disableCore1WDT();

  pinMode(r1, OUTPUT);
  pinMode(r2, OUTPUT);
  pinMode(r3, OUTPUT);
  pinMode(r4, OUTPUT);

  digitalWrite(r1, LOW);
  digitalWrite(r2, LOW);
  digitalWrite(r3, LOW);
  digitalWrite(r4, LOW);

  pinMode(alcak, INPUT_PULLUP);
  pinMode(depoust, INPUT);
  pinMode(depoalt, INPUT);

  String s5  = eeprom_oku(200);
  String s19 = eeprom_oku(250);

  if (s5.length() > 0 && s5.toInt() > 0)  sure5lt  = s5.toInt();
  if (s19.length() > 0 && s19.toInt() > 0) sure19lt = s19.toInt();

  String ap = eeprom_oku(300);
  if (ap.length() == 0) {
    Aktif_Pasif = 1;
    eeprom_yaz(300, "1");
  } else {
    Aktif_Pasif = ap.toInt();
  }
  sureleriEEPROMdanYukle();
}

void loop()
{
  if (otaMode) 
  { 
    if (millis() - otaLastDataTime > OTA_TIMEOUT) 
    {
      Update.abort();
      otaMode = false;
      Serial.print("OTA_TIMEOUT*");
    } 
    return;
  }

  alcak_d   = digitalRead(alcak);
  depoust_d = seviyeOkuPullupPencere(depoust);
  depoalt_d = seviyeOkuPullupPencere(depoalt);

  depodolum();
  dolumKontrolunuYap();
  usb_kontrol();
  bt_kontrol();
  role3StateHandler();

  delay(50);
}

int seviyeOkuPullupPencere(int pin)
{
  int say = 0;
  pinMode(pin, INPUT_PULLUP);
  delay(2);

  for (int i = 0; i < TEKRAR; i++) {
    say += digitalRead(pin);
    delay(OLCUM_PENCERESI_MS / TEKRAR);
  }

  pinMode(pin, INPUT);
  return (say >= (TEKRAR / 2 + 1)) ? HIGH : LOW;
}

void role3StateHandler()
{
  if (!role3Calisiyor) return;

  unsigned long now = millis();

  if (anlikDolumDurumu == DURUM_ON_HAZIRLIK_5LT)
  {
    if (now - role3BaslangicZamani >= sureRole3_5lt)
    {
      digitalWrite(r3, LOW);   // 🔴 RÖLE 3 KES
      role3Calisiyor = false;

      anlikDolumDurumu = DURUM_DOLDURULUYOR_5LT;
      dolumBaslangicZamani = now;
      dolum_d = 3;

      digitalWrite(r2, HIGH);
    }
  }
  else if (anlikDolumDurumu == DURUM_ON_HAZIRLIK_19LT)
  {
    if (now - role3BaslangicZamani >= sureRole3_19lt)
    {
      digitalWrite(r3, LOW);   // 🔴 RÖLE 3 KES
      role3Calisiyor = false;

      anlikDolumDurumu = DURUM_DOLDURULUYOR_19LT;
      dolumBaslangicZamani = now;
      dolum_d = 4;

      digitalWrite(r2, HIGH);
    }
  }
}

void dolumKontrolunuYap()
{
  unsigned long gecenSure = millis() - dolumBaslangicZamani;

  if (anlikDolumDurumu == DURUM_DOLDURULUYOR_5LT && gecenSure >= sure5lt) {
    digitalWrite(r2, LOW);
    anlikDolumDurumu = DURUM_BOS;
    dolum_d = 0;
  }

  if (anlikDolumDurumu == DURUM_DOLDURULUYOR_19LT && gecenSure >= sure19lt) {
    digitalWrite(r2, LOW);
    anlikDolumDurumu = DURUM_BOS;
    dolum_d = 0;
  }

  if (anlikDolumDurumu == DURUM_BOS)
  {
    role3Calisiyor = false;
    digitalWrite(r3, LOW);
  }
}

void ota_usb_write(uint8_t *data, size_t len)
{
  if (!otaMode) return;
  size_t w = Update.write(data, len);
  if (w != len) 
  {
    Serial.print("OTA_WRITE_ERR*");
    Update.abort();
    otaMode = false;
  }
  otaWritten += len;
  otaLastDataTime = millis();
}

void depodolum()
{
  if (Aktif_Pasif == 0) return;

  if (alcak_d == 0 && depoust_d == 1) {
    if (!depoDolduFlag) {
      depoDolduFlag = true;
      depoDolduZaman = millis();
    }
    uretim_d = 1;
    digitalWrite(r1, HIGH);
    return;
  }

  if (depoDolduFlag) {
    if (millis() - depoDolduZaman <= 60000UL) {
      uretim_d = 1;
      digitalWrite(r1, HIGH);
      return;
    } else {
      depoDolduFlag = false;
    }
  }

  uretim_d = 0;
  digitalWrite(r1, LOW);
}

void su_verme_5lt()
{
  if (Aktif_Pasif == 0 || depoalt_d == 1) return;
  if (anlikDolumDurumu == DURUM_BOS)
  {
    anlikDolumDurumu = DURUM_ON_HAZIRLIK_5LT;
    role3BaslangicZamani = millis();
    role3Calisiyor = true;

    digitalWrite(r3, HIGH);   // Röle 3 AÇ
    return;
  }

  if (anlikDolumDurumu == DURUM_ON_HAZIRLIK_5LT && role3Calisiyor)
  {
    if (millis() - role3BaslangicZamani >= sureRole3_5lt)
    {
      digitalWrite(r3, LOW);  // Röle 3 KAPAT
      role3Calisiyor = false;

      anlikDolumDurumu = DURUM_DOLDURULUYOR_5LT;
      dolumBaslangicZamani = millis();
      dolum_d = 3;

      digitalWrite(r2, HIGH); // Röle 2 AÇ
    }
  }
}

void su_verme_19lt()
{
  if (Aktif_Pasif == 0 || depoalt_d == 1) return;

  if (anlikDolumDurumu == DURUM_BOS)
  {
    anlikDolumDurumu = DURUM_ON_HAZIRLIK_19LT;
    role3BaslangicZamani = millis();
    role3Calisiyor = true;

    digitalWrite(r3, HIGH);
    return;
  }

  if (anlikDolumDurumu == DURUM_ON_HAZIRLIK_19LT && role3Calisiyor)
  {
    if (millis() - role3BaslangicZamani >= sureRole3_19lt)
    {
      digitalWrite(r3, LOW);
      role3Calisiyor = false;

      anlikDolumDurumu = DURUM_DOLDURULUYOR_19LT;
      dolumBaslangicZamani = millis();
      dolum_d = 4;

      digitalWrite(r2, HIGH);
    }
  }
}

void sureleriEEPROMdanYukle()
{
  EEPROM.get(ADR_SURE_5LT,  sureRole3_5lt);
  EEPROM.get(ADR_SURE_19LT, sureRole3_19lt);

  // EEPROM boş / saçma değer kontrolü
  if (sureRole3_5lt == 0 || sureRole3_5lt > 15000)
  {
    sureRole3_5lt = 3000;
    EEPROM.put(ADR_SURE_5LT, sureRole3_5lt);
  }

  if (sureRole3_19lt == 0 || sureRole3_19lt > 60000)
  {
    sureRole3_19lt = 11000;
    EEPROM.put(ADR_SURE_19LT, sureRole3_19lt);
  }

  EEPROM.commit();
}

void cevapYaz(String s)
{
  Serial.print(s);
  SerialBT.print(s);
}

void role3SureGuncelle_5lt(unsigned long ms)
{
  if (ms < 100 || ms > 15000) return; // güvenlik
  sureRole3_5lt = ms;
  EEPROM.put(ADR_SURE_5LT, sureRole3_5lt);
  EEPROM.commit();
}

void role3SureGuncelle_19lt(unsigned long ms)
{
  if (ms < 100 || ms > 60000) return;
  sureRole3_19lt = ms;
  EEPROM.put(ADR_SURE_19LT, sureRole3_19lt);
  EEPROM.commit();
}

void bt_kontrol()
{
  static unsigned long lastByteTimeBT = 0;
  static String tempBT = "";

  while (SerialBT.available() > 0) {
    char c = (char)SerialBT.read();
    lastByteTimeBT = millis();

    if (c >= 32 && c <= 126) tempBT += c;

    if (c == '*') {
      tempBT.trim();
      if (tempBT.length() >= 3) {
        String pass_giris = tempBT.substring(0, 3);
        String gelen     = tempBT.substring(3);

        if (pass_giris == "112") su_verme_5lt();
        else if (pass_giris == "113") su_verme_19lt();
        else if (pass_giris == "321") { eeprom_yaz(200, gelen); sure5lt  = eeprom_oku(200).toInt(); }
        else if (pass_giris == "322") { eeprom_yaz(250, gelen); sure19lt = eeprom_oku(250).toInt(); }
        else if (pass_giris == "340") durum_gonder();
        else if (pass_giris == "351")
        {
          unsigned long v = gelen.toInt();
          role3SureGuncelle_5lt(v);
          cevapYaz("OK*");
        }
        else if (pass_giris == "352")
        {
          unsigned long v = gelen.toInt();
          role3SureGuncelle_19lt(v);
          cevapYaz("OK*");
        }
        else if (pass_giris == "PIN") cevapYaz("PONG*");
        else if (pass_giris == "450") {
          String d = cihazHazirMiKontrolEt();
          cevapYaz(d == "HAZIR" ? "111*" : "000:" + d + "*");
        }
      }
      tempBT = "";
    }
  }

  if (tempBT.length() > 0 && millis() - lastByteTimeBT > 100) tempBT = "";
}

void usb_kontrol()
{
  static unsigned long lastByteTime = 0;
  static String tempBuffer = "";

  while (Serial.available() > 0) 
  {
    char c = (char)Serial.read();
    if (otaMode) 
    {
      uint8_t b = (uint8_t)c;
      ota_usb_write(&b, 1);
      continue;
    }
    lastByteTime = millis();

    if (c >= 32 && c <= 126) tempBuffer += c;

    if (c == '*') 
    {
      if (tempBuffer.startsWith("OTA_START:")) 
      {
        otaTotalSize = tempBuffer.substring(10).toInt();
        otaWritten = 0;
        otaMode = true;
        if (Update.begin(otaTotalSize)) 
        {
          otaMode = true;
          otaLastDataTime = millis();
          Serial.print("OTA_READY*");
        } 
        else 
        {
          Serial.print("OTA_FAIL_BEGIN*");
        } 
      }
      else if (tempBuffer == "OTA_END") 
      {
        if (Update.end(true)) 
        {
          Serial.print("OTA_OK*");
          delay(500);
          ESP.restart();
        } 
        else 
        {
          Serial.print("OTA_FAIL_END*");
          otaMode = false;
        }
      }
      tempBuffer.trim();
      // 🔍 Firmware versiyon sorgusu
      if (tempBuffer == "VER?") 
      {
        Serial.print(FW_VERSION);
        Serial.print("*");
        tempBuffer = "";
        return;
      }
      if (tempBuffer.length() >= 3) 
      {
        String pass_giris = tempBuffer.substring(0, 3);
        String gelen     = tempBuffer.substring(3);
        if (pass_giris == "112") su_verme_5lt();
        else if (pass_giris == "113") su_verme_19lt();
        else if (pass_giris == "321") { eeprom_yaz(200, gelen); sure5lt  = eeprom_oku(200).toInt(); }
        else if (pass_giris == "322") { eeprom_yaz(250, gelen); sure19lt = eeprom_oku(250).toInt(); }
        else if (pass_giris == "340") durum_gonder();
        else if (pass_giris == "351")  // 5 LT röle-3 süresi
        {
          unsigned long v = gelen.toInt();
          role3SureGuncelle_5lt(v);
          Serial.print("OK*");
        }
        else if (pass_giris == "352") // 19 LT röle-3 süresi
        {
          unsigned long v = gelen.toInt();
          role3SureGuncelle_19lt(v);
          Serial.print("OK*");
        }
        else if (pass_giris == "PIN") Serial.print("PONG*");
        else if (pass_giris == "450") 
        {
          String d = cihazHazirMiKontrolEt();
          Serial.print(d == "HAZIR" ? "111*" : "000:" + d + "*");
        }
      }
      tempBuffer = "";
      Serial.flush();
    }
  }
  if (tempBuffer.length() > 0 && millis() - lastByteTime > 100) tempBuffer = "";
}

void durum_gonder()
{
  String msg = "{";
  msg += "\"SURE5\":" + String(sure5lt) + ",";
  msg += "\"SURE19\":" + String(sure19lt) + ",";
  msg += ",\"C_5LT\":"  + String(sureRole3_5lt);
  msg += ",\"C_19LT\":" + String(sureRole3_19lt);
  msg += "\"ALCAK\":" + String(alcak_d) + ",";
  msg += "\"YUKSEK\":" + String(depoust_d) + ",";
  msg += "\"DOLUM\":" + String(dolum_d) + ",";
  msg += "\"URETIM\":" + String(uretim_d) + ",";
  msg += "\"AKTIF\":" + String(Aktif_Pasif);
  msg += "}*";

  cevapYaz(msg);
}

String cihazHazirMiKontrolEt()
{
  if (Aktif_Pasif == 0) return "CIHAZ_PASIF";
  if (anlikDolumDurumu != DURUM_BOS) return "DOLUM_YAPILIYOR";
  if (depoalt_d == 1) return "ANA_DEPO_BOS";
  return "HAZIR";
}

void eeprom_yaz(int adres, String veri)
{
  byte len = veri.length();
  if (len > 50) len = 50;

  EEPROM.write(adres, len);
  for (int i = 0; i < len; i++)
    EEPROM.write(adres + 1 + i, veri[i]);

  EEPROM.commit();
}

String eeprom_oku(int adres)
{
  int len = EEPROM.read(adres);
  if (len <= 0 || len > 50) return "";

  char data[len + 1];
  for (int i = 0; i < len; i++)
    data[i] = EEPROM.read(adres + 1 + i);

  data[len] = '\0';
  return String(data);
}