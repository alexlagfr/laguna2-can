// iPhone en Bluetooth LE : heure (CTS) et lecture en cours (AMS / CarPlay).
// Le dialogue avec iOS est celui de l'ancien firmware, validé avec le téléphone.
#include "trace.h"
#include "app.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <BLESecurity.h>
#include <esp_gap_ble_api.h>
#include <esp_gattc_api.h>
#include <esp_gatt_common_api.h>
#include <sys/time.h>
#include <time.h>

// ============================================================================
// UUIDs Officiels Apple BLE en Little-Endian (pour l'API native esp_gattc)
// ============================================================================
// AMS Service: 89D3502B-0F36-433A-8EF4-C502AD55F8DC
static const uint8_t AMS_SVC_UUID128[16] = {
    0xDC, 0xF8, 0x55, 0xAD, 0x02, 0xC5, 0xF4, 0x8E,
    0x3A, 0x43, 0x36, 0x0F, 0x2B, 0x50, 0xD3, 0x89
};

// AMS Remote Command: 9B3C81D8-57B1-4A8A-B8DF-0E56F7CA51C2
static const uint8_t AMS_REMOTE_CMD_UUID128[16] = {
    0xC2, 0x51, 0xCA, 0xF7, 0x56, 0x0E, 0xDF, 0xB8,
    0x8A, 0x4A, 0xB1, 0x57, 0xD8, 0x81, 0x3C, 0x9B
};

// AMS Entity Update: 2F7CABCE-808D-411F-9A0C-BB92BA96C102
static const uint8_t AMS_ENTITY_UPD_UUID128[16] = {
    0x02, 0xC1, 0x96, 0xBA, 0x92, 0xBB, 0x0C, 0x9A,
    0x1F, 0x41, 0x8D, 0x80, 0xCE, 0xAB, 0x7C, 0x2F
};

// ============================================================================
// État partagé inter-coeurs (Core 0 BLE <-> Core 1 UI)
static portMUX_TYPE s_bleMux = portMUX_INITIALIZER_UNLOCKED;

static volatile bool     s_bleConnected        = false;
static volatile bool     s_gattcOpened         = false;
static volatile bool     s_authCompleted       = false;
static volatile bool     s_searchStarted       = false;
static volatile bool     s_searchCompleted     = false;
static volatile bool     s_servicesSubscribed  = false;
static volatile uint32_t s_connectTimeMs       = 0;

static esp_gatt_if_t     s_gattc_if            = ESP_GATT_IF_NONE;
static uint16_t          s_conn_id             = 0xFFFF;
static esp_bd_addr_t     s_peerAddr            = { 0 };
static esp_ble_addr_type_t s_peerAddrType      = BLE_ADDR_TYPE_RANDOM;

static uint16_t          s_cts_start_handle    = 0;
static uint16_t          s_cts_end_handle      = 0;
static uint16_t          s_cts_char_handle     = 0;

static uint16_t          s_ams_start_handle    = 0;
static uint16_t          s_ams_end_handle      = 0;
static uint16_t          s_ams_entity_upd_handle = 0;
static uint16_t          s_ams_remote_cmd_handle = 0;

static volatile bool     s_clockSynced         = false;
static volatile bool     s_mediaPlaying        = false;
static volatile float    s_mediaDurationSec    = 0.0f;
static volatile float    s_mediaElapsedSec     = 0.0f;
static volatile float    s_mediaPlaybackRate   = 0.0f;
static volatile uint32_t s_mediaLastUpdateMs   = 0;
static char              s_mediaTitle[96]      = "";
static char              s_mediaArtist[96]     = "";
static char              s_mediaApp[32]        = "";
static char              s_mediaAlbum[96]      = "";
static volatile float    s_mediaVolume         = -1.0f;

static BLEServer*        s_pServer             = nullptr;
static volatile int16_t  s_pendingCmd          = -1;

// ============================================================================
// Copie sans couper un caractère UTF-8 en deux
static void copyUtf8(char* dst, size_t max, const char* src, size_t len) {
    size_t n = len < max - 1 ? len : max - 1;
    while (n > 0 && n < len && ((uint8_t)src[n] & 0xC0) == 0x80) n--;
    memcpy(dst, src, n);
    dst[n] = 0;
}

static void parseCtsPayload(const uint8_t* p, size_t len) {
    if (!p || len < 7) return;
    int year = p[0] | (p[1] << 8);
    if (p[4] > 23 || p[5] > 59 || p[6] > 59) return;
    ble::setClock(p[4], p[5], p[6], p[3], p[2], year);
}

// PlaybackInfo AMS : "<état>,<vitesse>,<position>"
static void parsePlaybackInfo(const char* str) {
    s_mediaPlaying = atoi(str) == 1;
    const char* c = strchr(str, ',');
    if (!c) return;
    char* end = nullptr;
    s_mediaPlaybackRate = strtof(c + 1, &end);
    if (end && *end == ',') s_mediaElapsedSec = strtof(end + 1, nullptr);
    s_mediaLastUpdateMs = millis();
}

static void parseAmsEntityUpdate(const uint8_t* p, size_t len) {
    if (!p || len < 3) return;
    uint8_t entity = p[0], attr = p[1];
    char val[96];
    copyUtf8(val, sizeof val, (const char*)p + 3, len - 3);
    portENTER_CRITICAL(&s_bleMux);
    if (entity == 0x00) {
        if (attr == 0x00) copyUtf8(s_mediaApp, sizeof s_mediaApp, val, strlen(val));
        else if (attr == 0x01) parsePlaybackInfo(val);
        else if (attr == 0x02) s_mediaVolume = strtof(val, nullptr);
    } else if (entity == 0x02) {
        if (attr == 0x00) copyUtf8(s_mediaArtist, sizeof s_mediaArtist, val, strlen(val));
        else if (attr == 0x01) copyUtf8(s_mediaAlbum, sizeof s_mediaAlbum, val, strlen(val));
        else if (attr == 0x02) {
            if (strcmp(s_mediaTitle, val) != 0) { s_mediaElapsedSec = 0; s_mediaLastUpdateMs = millis(); }
            strcpy(s_mediaTitle, val);
        } else if (attr == 0x03) {
            float d = strtof(val, nullptr);
            if (d > 0) s_mediaDurationSec = d;
        }
    }
    portEXIT_CRITICAL(&s_bleMux);
}

static volatile uint32_t s_busyUntil = 0;   // échange Bluetooth en cours : horloge d'affichage lente
static void myGattcEventHandler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if, esp_ble_gattc_cb_param_t* param) {
    if (event != ESP_GATTC_NOTIFY_EVT && event != ESP_GATTC_READ_CHAR_EVT) {
        trace("ble client %d", (int)event);
        s_busyUntil = millis() + 3000;   // l'iPhone renégocie (services changés...) : horloge lente
    }
    switch (event) {
        case ESP_GATTC_REG_EVT: {
            if (param->reg.status == ESP_GATT_OK) {
                s_gattc_if = gattc_if;
                Serial.printf("[BLE GATTC] Interface cliente enregistree (gattc_if=%d)\n", gattc_if);
            }
            break;
        }

        case ESP_GATTC_CONNECT_EVT: {
            s_conn_id            = param->connect.conn_id;
            memcpy(s_peerAddr, param->connect.remote_bda, sizeof(esp_bd_addr_t));
            s_peerAddrType       = param->connect.ble_addr_type;
            s_bleConnected       = true;
            s_gattcOpened        = false;
            s_authCompleted      = false;
            s_searchStarted      = false;
            s_searchCompleted    = false;
            s_servicesSubscribed = false;
            s_cts_start_handle   = 0;
            s_cts_end_handle     = 0;
            s_cts_char_handle    = 0;
            s_ams_start_handle   = 0;
            s_ams_end_handle     = 0;
            s_ams_entity_upd_handle = 0;
            s_ams_remote_cmd_handle = 0;
            s_connectTimeMs      = millis();

            Serial.printf("[BLE GATTC] iPhone connecte (conn_id=%u, addrType=%d, %02X:%02X:%02X:%02X:%02X:%02X) -> Ouverture canal GATTC...\n",
                s_conn_id,
                (int)s_peerAddrType,
                s_peerAddr[0], s_peerAddr[1], s_peerAddr[2],
                s_peerAddr[3], s_peerAddr[4], s_peerAddr[5]);

            // Obligatoire en mode Peripheral Bluedroid pour allouer le CLCB (bta_gattc_init_clcb_conn) sur la connexion existante !
            esp_ble_gattc_open(gattc_if, param->connect.remote_bda, param->connect.ble_addr_type, true);
            break;
        }

        case ESP_GATTC_OPEN_EVT: {
            if (param->open.status == ESP_GATT_OK) {
                s_conn_id     = param->open.conn_id;
                s_gattcOpened = true;
                Serial.printf("[BLE GATTC] Canal client GATTC ouvert avec succes (conn_id=%u, mtu=%u) !\n",
                    param->open.conn_id, param->open.mtu);
                esp_ble_gattc_send_mtu_req(gattc_if, param->open.conn_id);
            } else {
                Serial.printf("[BLE GATTC] Erreur ouverture GATTC status=0x%02X, tentative fallback...\n", param->open.status);
                esp_ble_addr_type_t altType = (s_peerAddrType == BLE_ADDR_TYPE_RANDOM) ? BLE_ADDR_TYPE_PUBLIC : BLE_ADDR_TYPE_RANDOM;
                esp_ble_gattc_open(gattc_if, s_peerAddr, altType, true);
            }
            break;
        }

        case ESP_GATTC_CFG_MTU_EVT: {
            Serial.printf("[BLE GATTC] MTU negocie : %u octets (status=%d)\n",
                param->cfg_mtu.mtu, param->cfg_mtu.status);
            break;
        }

        case ESP_GATTC_SEARCH_RES_EVT: {
            esp_bt_uuid_t* uuid = &param->search_res.srvc_id.uuid;
            if (uuid->len == ESP_UUID_LEN_16 && uuid->uuid.uuid16 == 0x1805) {
                s_cts_start_handle = param->search_res.start_handle;
                s_cts_end_handle   = param->search_res.end_handle;
                Serial.printf("[BLE GATTC] Service Apple CTS (0x1805) trouve ! handles=[%u..%u]\n",
                    s_cts_start_handle, s_cts_end_handle);
            } else if (uuid->len == ESP_UUID_LEN_128 && memcmp(uuid->uuid.uuid128, AMS_SVC_UUID128, 16) == 0) {
                s_ams_start_handle = param->search_res.start_handle;
                s_ams_end_handle   = param->search_res.end_handle;
                Serial.printf("[BLE GATTC] Service Apple Media (AMS) trouve ! handles=[%u..%u]\n",
                    s_ams_start_handle, s_ams_end_handle);
            }
            break;
        }

        case ESP_GATTC_SEARCH_CMPL_EVT: {
            Serial.printf("[BLE GATTC] Recherche de services terminee (CTS=%u, AMS=%u)\n",
                s_cts_start_handle, s_ams_start_handle);
            s_searchCompleted = true;
            break;
        }

        case ESP_GATTC_READ_CHAR_EVT: {
            if (param->read.status == ESP_GATT_OK) {
                if (param->read.handle == s_cts_char_handle) {
                    parseCtsPayload(param->read.value, param->read.value_len);
                }
            } else {
                Serial.printf("[BLE GATTC] Read char handle=%u status=0x%02X (demande chiffrement si necessaire)\n",
                    param->read.handle, param->read.status);
                if (param->read.status == ESP_GATT_INSUF_AUTHENTICATION || param->read.status == ESP_GATT_INSUF_ENCRYPTION) {
                    esp_ble_set_encryption(s_peerAddr, ESP_BLE_SEC_ENCRYPT_MITM);
                }
            }
            break;
        }

        case ESP_GATTC_REG_FOR_NOTIFY_EVT: {
            if (param->reg_for_notify.status == ESP_GATT_OK) {
                uint16_t notifyHandle = param->reg_for_notify.handle;
                uint16_t count = 1;
                esp_gattc_descr_elem_t descrElem;
                esp_bt_uuid_t cccdUuid = {
                    .len = ESP_UUID_LEN_16,
                    .uuid = { .uuid16 = ESP_GATT_UUID_CHAR_CLIENT_CONFIG }
                };

                uint16_t startH = (notifyHandle == s_cts_char_handle) ? s_cts_start_handle : s_ams_start_handle;
                uint16_t endH   = (notifyHandle == s_cts_char_handle) ? s_cts_end_handle   : s_ams_end_handle;

                if (esp_ble_gattc_get_descr_by_char_handle(gattc_if, s_conn_id, notifyHandle, cccdUuid, &descrElem, &count) == ESP_GATT_OK && count > 0) {
                    uint16_t notifyEn = 1;
                    esp_ble_gattc_write_char_descr(
                        gattc_if, s_conn_id, descrElem.handle,
                        sizeof(notifyEn), (uint8_t*)&notifyEn,
                        ESP_GATT_WRITE_TYPE_RSP, ESP_GATT_AUTH_REQ_NONE
                    );
                    Serial.printf("[BLE GATTC] CCCD 0x2902 active sur handle=%u (descr=%u)\n", notifyHandle, descrElem.handle);
                } else {
                    (void)startH;
                    (void)endH;
                }
            }
            break;
        }

        case ESP_GATTC_NOTIFY_EVT: {
            if (param->notify.handle == s_cts_char_handle) {
                parseCtsPayload(param->notify.value, param->notify.value_len);
            } else if (param->notify.handle == s_ams_entity_upd_handle) {
                parseAmsEntityUpdate(param->notify.value, param->notify.value_len);
            }
            break;
        }

        case ESP_GATTC_DISCONNECT_EVT: {
            Serial.println("[BLE GATTC] Deconnexion detectee.");
            s_bleConnected       = false;
            s_gattcOpened        = false;
            s_authCompleted      = false;
            s_searchStarted      = false;
            s_searchCompleted    = false;
            s_servicesSubscribed = false;
            break;
        }

        default:
            break;
    }
}

// ============================================================================
// Callbacks Serveur BLE & Sécurité (Jumelage iOS + Bonding)
// ============================================================================
class LagunaServerCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer* pServer, esp_ble_gatts_cb_param_t* param) override {
        trace("ble connexion");
        memcpy(s_peerAddr, param->connect.remote_bda, sizeof(esp_bd_addr_t));
        s_bleConnected  = true;
        s_connectTimeMs = millis();
    }

    void onDisconnect(BLEServer* pServer) override {
        trace("ble déconnexion");
        Serial.println("[BLE] iPhone deconnecte - Relance de l'annonce BLE...");
        s_bleConnected       = false;
        s_gattcOpened        = false;
        s_authCompleted      = false;
        s_searchStarted      = false;
        s_searchCompleted    = false;
        s_servicesSubscribed = false;

        portENTER_CRITICAL(&s_bleMux);
        s_mediaPlaying = false;
        s_mediaDurationSec = 0.0f;
        s_mediaElapsedSec = 0.0f;
        s_mediaPlaybackRate = 0.0f;
        s_mediaVolume = -1.0f;
        portEXIT_CRITICAL(&s_bleMux);

        BLEDevice::startAdvertising();
    }
};

class LagunaSecurityCallbacks : public BLESecurityCallbacks {
    uint32_t onPassKeyRequest() override {
        return 123456;
    }
    void onPassKeyNotify(uint32_t pass_key) override {
        Serial.printf("[BLE SEC] PassKey Notify: %06u\n", pass_key);
    }
    bool onConfirmPIN(uint32_t pass_key) override {
        return true;
    }
    bool onSecurityRequest() override {
        return true;
    }
    void onAuthenticationComplete(esp_ble_auth_cmpl_t cmpl) override {
        trace("ble appairage %d", (int)cmpl.success);
        memcpy(s_peerAddr, cmpl.bd_addr, sizeof(esp_bd_addr_t));
        if (cmpl.success) {
            Serial.println("[BLE SEC] Jumelage / Chiffrement iPhone valide avec succes !");
        } else {
            Serial.printf("[BLE SEC] Statut auth=0x%02X -> Lancement recherche GATT...\n", cmpl.fail_reason);
        }
        s_authCompleted = true;
    }
};

// ============================================================================
// Tâche FreeRTOS sur Core 0 : Souscription aux caractéristiques CTS & AMS
// ============================================================================
static void subscribeToDiscoveredCharacteristics() {
    if (!s_bleConnected || s_gattc_if == ESP_GATT_IF_NONE || s_conn_id == 0xFFFF) return;

    // ------------------------------------------------------------------------
    // 1. Service Apple Current Time (CTS 0x1805 -> Char 0x2A2B)
    // ------------------------------------------------------------------------
    if (s_cts_start_handle > 0 && s_cts_end_handle > 0) {
        uint16_t count = 1;
        esp_gattc_char_elem_t charElem;
        esp_bt_uuid_t ctsCharUuid = {
            .len = ESP_UUID_LEN_16,
            .uuid = { .uuid16 = 0x2A2B }
        };

        if (esp_ble_gattc_get_char_by_uuid(s_gattc_if, s_conn_id, s_cts_start_handle, s_cts_end_handle, ctsCharUuid, &charElem, &count) == ESP_GATT_OK && count > 0) {
            s_cts_char_handle = charElem.char_handle;
            Serial.printf("[BLE CTS] Caracteristique Heure 0x2A2B trouvee (handle=%u) -> Lecture...\n", s_cts_char_handle);

            esp_ble_gattc_read_char(s_gattc_if, s_conn_id, s_cts_char_handle, ESP_GATT_AUTH_REQ_NONE);
            vTaskDelay(pdMS_TO_TICKS(120));

            if (charElem.properties & ESP_GATT_CHAR_PROP_BIT_NOTIFY) {
                esp_ble_gattc_register_for_notify(s_gattc_if, s_peerAddr, s_cts_char_handle);
                vTaskDelay(pdMS_TO_TICKS(120));
            }
        }
    }

    // ------------------------------------------------------------------------
    // 2. Service Apple Media Service (AMS -> Entity Update & Remote Command)
    // ------------------------------------------------------------------------
    if (s_ams_start_handle > 0 && s_ams_end_handle > 0) {
        uint16_t count = 1;
        esp_gattc_char_elem_t charElem;

        // 2a. Remote Command
        esp_bt_uuid_t remCmdUuid = { .len = ESP_UUID_LEN_128, .uuid = {} };
        memcpy(remCmdUuid.uuid.uuid128, AMS_REMOTE_CMD_UUID128, 16);
        if (esp_ble_gattc_get_char_by_uuid(s_gattc_if, s_conn_id, s_ams_start_handle, s_ams_end_handle, remCmdUuid, &charElem, &count) == ESP_GATT_OK && count > 0) {
            s_ams_remote_cmd_handle = charElem.char_handle;
            Serial.printf("[BLE AMS] Remote Command trouvee (handle=%u)\n", s_ams_remote_cmd_handle);
        }

        // 2b. Entity Update
        count = 1;
        esp_bt_uuid_t entUpdUuid = { .len = ESP_UUID_LEN_128, .uuid = {} };
        memcpy(entUpdUuid.uuid.uuid128, AMS_ENTITY_UPD_UUID128, 16);
        if (esp_ble_gattc_get_char_by_uuid(s_gattc_if, s_conn_id, s_ams_start_handle, s_ams_end_handle, entUpdUuid, &charElem, &count) == ESP_GATT_OK && count > 0) {
            s_ams_entity_upd_handle = charElem.char_handle;
            Serial.printf("[BLE AMS] Entity Update trouvee (handle=%u) -> Abonnement notifications...\n", s_ams_entity_upd_handle);

            esp_ble_gattc_register_for_notify(s_gattc_if, s_peerAddr, s_ams_entity_upd_handle);
            vTaskDelay(pdMS_TO_TICKS(350));

            // S'abonner à EntityIDPlayer (0x00) : Name(0x00), PlaybackInfo(0x01), Volume(0x02)
            uint8_t subPlayer[] = { 0x00, 0x00, 0x01, 0x02 };
            esp_ble_gattc_write_char(
                s_gattc_if, s_conn_id, s_ams_entity_upd_handle,
                sizeof(subPlayer), subPlayer,
                ESP_GATT_WRITE_TYPE_RSP, ESP_GATT_AUTH_REQ_NONE
            );
            vTaskDelay(pdMS_TO_TICKS(200));

            // S'abonner à EntityIDTrack (0x02) : Artist(0x00), Album(0x01), Title(0x02), Duration(0x03)
            uint8_t subTrack[] = { 0x02, 0x00, 0x01, 0x02, 0x03 };
            esp_ble_gattc_write_char(
                s_gattc_if, s_conn_id, s_ams_entity_upd_handle,
                sizeof(subTrack), subTrack,
                ESP_GATT_WRITE_TYPE_RSP, ESP_GATT_AUTH_REQ_NONE
            );
            Serial.println("[BLE AMS] Abonnement aux titres/artistes CarPlay actif !");
        }
    }

    s_servicesSubscribed = true;
}

// Échange Bluetooth en cours ou imminent : l'affichage passe en horloge lente pendant ce temps
static void quiet(uint32_t ms) {
    s_busyUntil = millis() + ms;
    vTaskDelay(pdMS_TO_TICKS(120));   // la boucle principale change d'horloge entre-temps
}

static void bleWorkerTask(void* pvParameters) {
    uint32_t lastCtsPollMs = 0;

    while (true) {
        // Dès que le canal GATTC est ouvert et que l'authentification est terminée (ou fallback 2.5s), lancer la découverte GATT
        if (s_bleConnected && s_gattcOpened && !s_searchStarted && s_gattc_if != ESP_GATT_IF_NONE && s_conn_id != 0xFFFF) {
            if (s_authCompleted || (millis() - s_connectTimeMs) > 2500) {
                s_searchStarted = true;
                vTaskDelay(pdMS_TO_TICKS(150));
                esp_err_t rc = esp_ble_gattc_search_service(s_gattc_if, s_conn_id, nullptr);
                Serial.printf("[BLE WORKER] Lancement recherche services GATT sur l'iPhone (conn_id=%u, rc=%d)...\n", s_conn_id, (int)rc);
            }
        }

        // Dès que ESP_GATTC_SEARCH_CMPL_EVT est reçu, souscrire aux caractéristiques
        if (s_bleConnected && s_searchCompleted && !s_servicesSubscribed) {
            subscribeToDiscoveredCharacteristics();
        }

        // Si l'heure n'a pas encore été lue (ex: jumelage accepté par l'utilisateur après la 1ère lecture), relire toutes les 3s
        if (s_bleConnected && s_servicesSubscribed && s_cts_char_handle != 0) {
            uint32_t interval = s_clockSynced ? 60000 : 3000;
            if ((millis() - lastCtsPollMs) >= interval) {
                lastCtsPollMs = millis();
                quiet(2500);
                esp_ble_gattc_read_char(s_gattc_if, s_conn_id, s_cts_char_handle, ESP_GATT_AUTH_REQ_NONE);

                // Si aucune piste n'a encore été reçue d'AMS après le jumelage, relancer la souscription AMS
                if (strlen(s_mediaTitle) == 0 && s_ams_entity_upd_handle != 0) {
                    uint8_t subPlayer[] = { 0x00, 0x00, 0x01, 0x02 };
                    esp_ble_gattc_write_char(
                        s_gattc_if, s_conn_id, s_ams_entity_upd_handle,
                        sizeof(subPlayer), subPlayer,
                        ESP_GATT_WRITE_TYPE_RSP, ESP_GATT_AUTH_REQ_NONE
                    );
                    vTaskDelay(pdMS_TO_TICKS(100));
                    uint8_t subTrack[] = { 0x02, 0x00, 0x01, 0x02, 0x03 };
                    esp_ble_gattc_write_char(
                        s_gattc_if, s_conn_id, s_ams_entity_upd_handle,
                        sizeof(subTrack), subTrack,
                        ESP_GATT_WRITE_TYPE_RSP, ESP_GATT_AUTH_REQ_NONE
                    );
                }
            }
        }

        // Envoi éventuel d'une commande multimédia (Play/Pause/Next/Prev)
        if (s_bleConnected && s_servicesSubscribed && s_pendingCmd >= 0 && s_ams_remote_cmd_handle != 0) {
            uint8_t cmdByte = (uint8_t)s_pendingCmd;
            s_pendingCmd = -1;
            quiet(2000);
            esp_ble_gattc_write_char(
                s_gattc_if, s_conn_id, s_ams_remote_cmd_handle,
                1, &cmdByte,
                ESP_GATT_WRITE_TYPE_RSP, ESP_GATT_AUTH_REQ_NONE
            );
            Serial.printf("[BLE AMS] Commande envoyee a l'iPhone : %u\n", cmdByte);
        }

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

namespace ble {

void begin() {
    Serial.println("[BLE] Initialisation de 'Laguna Cockpit' (Apple AMS + CTS)...");

    BLEDevice::init("Laguna Cockpit");
    BLEDevice::setMTU(256);

    // Enregistrement du handler GATTC natif dès le démarrage !
    BLEDevice::setCustomGattcHandler(myGattcEventHandler);
    esp_ble_gattc_app_register(0);

    // Configuration Sécurité & Bonding NVS obligatoire pour iOS (déclenche la pop-up "Jumeler" sur l'iPhone)
    BLEDevice::setEncryptionLevel(ESP_BLE_SEC_ENCRYPT_MITM);
    BLEDevice::setSecurityCallbacks(new LagunaSecurityCallbacks());

    BLESecurity* pSecurity = new BLESecurity();
    pSecurity->setAuthenticationMode(ESP_LE_AUTH_REQ_SC_MITM_BOND);
    pSecurity->setCapability(ESP_IO_CAP_NONE);
    pSecurity->setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
    pSecurity->setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);

    // Création du serveur BLE
    s_pServer = BLEDevice::createServer();
    s_pServer->setCallbacks(new LagunaServerCallbacks());

    // Service HID / Device Info + caractéristique protégée pour forcer iOS à demander le jumelage dès le clic
    BLEService* pDevInfoSvc = s_pServer->createService(BLEUUID((uint16_t)0x180A));
    BLECharacteristic* pMfgChar = pDevInfoSvc->createCharacteristic(
        BLEUUID((uint16_t)0x2A29), BLECharacteristic::PROPERTY_READ
    );
    pMfgChar->setAccessPermissions(ESP_GATT_PERM_READ_ENCRYPTED);
    pMfgChar->setValue("Renault Sport");
    pDevInfoSvc->start();

    // Construction de la trame d'annonce (Advertisement) avec Service Solicitation AMS (0x15) + CTS (0x14)
    BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();

    BLEAdvertisementData advData;
    advData.setFlags(ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT);
    advData.setAppearance(0x00C0);

    const char amsSolicitBytes[] = {
        17,
        0x15,
        (char)0xDC, (char)0xF8, (char)0x55, (char)0xAD,
        (char)0x02, (char)0xC5, (char)0xF4, (char)0x8E,
        (char)0x3A, (char)0x43, (char)0x36, (char)0x0F,
        (char)0x2B, (char)0x50, (char)0xD3, (char)0x89
    };
    advData.addData(String(amsSolicitBytes, sizeof(amsSolicitBytes)));

    const char ctsSolicitBytes[] = {
        3,
        0x14,
        0x05, 0x18
    };
    advData.addData(String(ctsSolicitBytes, sizeof(ctsSolicitBytes)));

    pAdvertising->setAdvertisementData(advData);

    BLEAdvertisementData scanRespData;
    scanRespData.setName("Laguna Cockpit");
    pAdvertising->setScanResponseData(scanRespData);

    pAdvertising->setMinPreferred(0x06);
    pAdvertising->setMaxPreferred(0x12);
    BLEDevice::startAdvertising();

    xTaskCreatePinnedToCore(
        bleWorkerTask,
        "BLEMediaTask",
        6144,
        nullptr,
        1,
        nullptr,
        0
    );

    Serial.println("[BLE] Pret ! Visible sous le nom 'Laguna Cockpit' dans les reglages Bluetooth de l'iPhone.");

}

void read(Media& m) {
    m.connected = s_bleConnected;
    m.clockValid = s_clockSynced;
    if (s_clockSynced) {
        time_t now;
        time(&now);
        struct tm t;
        localtime_r(&now, &t);
        m.hour = t.tm_hour;
        m.minute = t.tm_min;
        m.second = t.tm_sec;
        bool dated = t.tm_year >= 125;
        m.day = dated ? t.tm_mday : 0;
        m.month = dated ? t.tm_mon + 1 : 0;
        m.weekday = t.tm_wday;
    }
    portENTER_CRITICAL(&s_bleMux);
    m.playing = s_mediaPlaying;
    memcpy(m.title, s_mediaTitle, sizeof m.title);
    memcpy(m.artist, s_mediaArtist, sizeof m.artist);
    memcpy(m.app, s_mediaApp, sizeof m.app);
    memcpy(m.album, s_mediaAlbum, sizeof m.album);
    m.phoneVolume = s_mediaVolume;
    float pos = s_mediaElapsedSec, dur = s_mediaDurationSec;
    if (s_mediaPlaying && s_mediaPlaybackRate > 0) pos += (millis() - s_mediaLastUpdateMs) / 1000.0f * s_mediaPlaybackRate;
    portEXIT_CRITICAL(&s_bleMux);
    m.duration = dur;
    m.elapsed = dur > 0 && pos > dur ? dur : pos;
}

void setClock(int hour, int minute, int second, int day, int month, int year) {
    struct tm t = {};
    t.tm_year = year >= 2000 ? year - 1900 : 70;   // année inconnue : pas de date affichée
    t.tm_mon = month >= 1 && month <= 12 ? month - 1 : 0;
    t.tm_mday = day >= 1 && day <= 31 ? day : 1;
    t.tm_hour = hour;
    t.tm_min = minute;
    t.tm_sec = second;
    t.tm_isdst = -1;
    struct timeval tv = {mktime(&t), 0};
    settimeofday(&tv, nullptr);
    s_clockSynced = true;
}

bool command(uint8_t cmd) {
    if (!s_bleConnected || !s_servicesSubscribed || !s_ams_remote_cmd_handle) return false;
    s_pendingCmd = cmd;
    return true;
}

bool busy() {
    if ((int32_t)(s_busyUntil - millis()) > 0) return true;
    static uint32_t lastChange = 0;
    static bool wasConnected = false, wasSubscribed = false;
    bool c = s_bleConnected, sub = s_servicesSubscribed;
    if (c != wasConnected || sub != wasSubscribed) { lastChange = millis(); wasConnected = c; wasSubscribed = sub; }
    return (c && !sub) || millis() - lastChange < 3000;
}

}  // namespace ble
