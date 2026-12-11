# CAN_Router Katmanı Dokümantasyonu

`CAN_Router`, STM32F407 için yazılmış alt `CAN_Driver` katmanı üzerinde çalışan, gelen 11-bit standart CAN çerçevelerini cihaz bazında yönlendiren ve opsiyonel **heartbeat (canlılık/zaman aşımı)** takibi yapan bir **ana döngü (main-loop)** yazılım katmanıdır.

---

## 1. Mimari ve Çalışma Prensibi

1. **Çerçeve Alma (`CAN_Router_Process`):** Alt sürücüdeki `can_receive_frame(&frame)` fonksiyonu kuyruk boşalana kadar okunur ve her çerçeve kayıtlı cihaz tablolarıyla karşılaştırılır.
2. **ID Eşleştirme:** Gelen `frame->std_id` değeri, tanımlı cihazların `ids[]` dizilerinde tam eşleşme ile aranır. Eşleşme bulunursa ilgili cihazın `on_rx` callback fonksiyonu çağrılır.
3. **Heartbeat ve Zaman Aşımı:** Cihaz için geçerli bir `hb_index` ve `timeout_ms > 0` tanımlanmışsa:
   - `ids[hb_index]` ID'li çerçeve geldiğinde cihazın son görülme zamanı (`last_tick`) güncellenir ve durumu canlı (`alive = true`) yapılır.
   - Cihaz daha önce görülmüş ve bağlantısı kopmuşsa tekrar heartbeat geldiğinde `on_recovered` tetiklenir.
   - `timeout_ms` süresi boyunca heartbeat gelmezse cihaz `alive = false` olur ve `on_lost` tetiklenir.

---

## 2. Kritik Kurallar ve Kısıtlamalar

- **Statik / Global Ömür:** `CAN_Router_Init()` fonksiyonu `devices` tablosunu ve `ids[]` dizilerini kopyalamaz; yalnızca adreslerini saklar. Bu diziler `static` veya global tanımlanmalıdır.
- **Main-Loop Güvenliği:** `CAN_Router_Process()`, tetiklenen callback'ler ve getter fonksiyonları **ISR-safe değildir**. Kesme (interrupt) içinden çağrılmamalıdır.
- **Standart ID Sınırı:** Yalnızca `0x000..0x7FF` (11-bit) standart ID'ler desteklenir. Gönderim fonksiyonları `0x7FF` üzerindeki ID'leri `false` döndürerek reddeder.
- **RTR Çerçeveleri:** RTR çerçeveleri de veri çerçeveleri gibi yönlendirilir ve heartbeat ID'si ile eşleşirse canlılığı yeniler; gerekirse callback içinde `frame->rtr` bayrağı kontrol edilmelidir.

---

## 3. Veri Yapıları ve Sabitler (`CAN_Router.h`)

| Öğe | Açıklama |
| :--- | :--- |
| `CAN_ROUTER_MAX_DEVICES` | Desteklenen maksimum cihaz sayısı (varsayılan `8U`). |
| `CAN_ROUTER_HB_NONE` | `hb_index` alanına verildiğinde heartbeat takibini devre dışı bırakır (`0xFFU`). |
| `CAN_Device_t` | Tek bir CAN cihazının ID listesini, heartbeat ayarlarını ve callback fonksiyonlarını tutan yapı. |
| `CAN_Router_Stats_t` | `rx_dispatched` (yönlendirilen), `rx_unmatched` (eşleşmeyen) ve `hb_losses` (zaman aşımı) sayaçlarını tutar. |

### `CAN_Device_t` Alanları

- `name`: Cihazın metin adı (opsiyonel, `NULL` olabilir).
- `ids`: Dinlenecek 11-bit CAN ID dizisi.
- `id_count`: `ids` dizisindeki eleman sayısı.
- `hb_index`: `ids[]` içinde heartbeat olarak izlenecek ID'nin indeksi.
- `timeout_ms`: Heartbeat zaman aşımı süresi (`0` ise zaman aşımı kapalıdır).
- `on_rx`: Eşleşen çerçeve geldiğinde çağrılan fonksiyon (`NULL` olabilir).
- `on_lost`: Heartbeat zaman aşımında çağrılan fonksiyon (`NULL` olabilir).
- `on_recovered`: Kopan bağlantı yeniden kurulduğunda çağrılan fonksiyon (`NULL` olabilir).

---

## 4. API Fonksiyonları

- `void CAN_Router_Init(const CAN_Device_t *devices, uint8_t count)`  
  Router durumunu ve istatistikleri sıfırlar, cihaz tablosunu kaydeder.
- `void CAN_Router_Process(void)`  
  `while (1)` ana döngüsünde sürekli çağrılır; gelen çerçeveleri dağıtır ve zaman aşımlarını kontrol eder.
- `bool CAN_Router_Send(uint16_t id, const uint8_t *data, uint8_t dlc)`  
  `0x000..0x7FF` aralığındaki standart veri çerçevesini alt sürücü üzerinden gönderir.
- `bool CAN_Router_SendRTR(uint16_t id, uint8_t dlc)`  
  Standart RTR (veri talep) çerçevesi gönderir.
- `bool CAN_Router_IsAlive(uint8_t dev_idx)`  
  İlgili cihazın heartbeat durumunun aktif (`true`) olup olmadığını döndürür.
- `uint32_t CAN_Router_GetLastSeen(uint8_t dev_idx)`  
  Cihazdan son heartbeat alınan `HAL_GetTick()` değerini döndürür (hiç görülmediyse `0`).
- `uint8_t CAN_Router_GetDeviceCount(void)`  
  Kayıtlı cihaz sayısını döndürür.
- `void CAN_Router_GetStats(CAN_Router_Stats_t *out)`  
  Router paket ve zaman aşımı istatistiklerini `out` yapısına kopyalar.

---

## 5. `main.c` Entegrasyon Örneği (Yalnızca BMS)

```c
#include "main.h"
#include "CAN_Router.h"

extern void CAN_Driver_Init(void); // Alt CAN donanım sürücüsünü başlatır

enum
{
    DEV_BMS = 0, // BMS cihaz indeksi
    DEV_COUNT    // Toplam cihaz sayısı (otomatik 1 olur)
};

// BMS'ten dinlenecek standart 11-bit CAN ID'leri
static const uint16_t s_bms_ids[] = {
    0x100U, // [0] Heartbeat
    0x101U, // [1] Paket gerilimi, akım ve SOC
    0x102U, // [2] Min/max hücre gerilimleri
    0x103U, // [3] Sıcaklık verileri
    0x104U, // [4] Hata/alarm bayrakları
    0x105U  // [5] Şarj/deşarj limitleri ve kontaktör durumu
};

static void On_BMS_Rx(uint8_t dev_idx, const can_frame_t *frame)
{
    (void)dev_idx;

    if ((frame == NULL) || frame->rtr) // Geçersiz veya RTR çerçevesini ayır
    {
        return;
    }

    switch (frame->std_id)
    {
        case 0x100U: break; // Heartbeat verisi
        case 0x101U: break; // Gerilim, akım ve SOC çöz
        case 0x102U: break; // Min/max hücre gerilimlerini çöz
        case 0x103U: break; // Sıcaklık verilerini çöz
        case 0x104U: break; // Arıza bayraklarını kontrol et
        case 0x105U: break; // Akım limitleri ve röle durumunu güncelle
        default:     break;
    }
}

static void On_BMS_Lost(uint8_t dev_idx)
{
    (void)dev_idx;
    // 500 ms boyunca heartbeat gelmedi; güvenli duruma geç
}

static void On_BMS_Recovered(uint8_t dev_idx)
{
    (void)dev_idx;
    // BMS bağlantısı yeniden sağlandı
}

static const CAN_Device_t s_can_devices[DEV_COUNT] = {
    [DEV_BMS] = {
        .name         = "BMS",
        .ids          = s_bms_ids,
        .id_count     = (uint8_t)(sizeof(s_bms_ids) / sizeof(s_bms_ids[0])),
        .hb_index     = 0U,              // s_bms_ids[0] (0x100U) heartbeat
        .timeout_ms   = 500U,            // 500 ms zaman aşımı
        .on_rx        = On_BMS_Rx,
        .on_lost      = On_BMS_Lost,
        .on_recovered = On_BMS_Recovered
    },
};

int main(void)
{
    HAL_Init();
    SystemClock_Config();

    CAN_Driver_Init();                         // Alt CAN sürücüsünü başlat
    CAN_Router_Init(s_can_devices, DEV_COUNT); // Router katmanını başlat

    uint32_t last_tx_tick = HAL_GetTick();

    while (1)
    {
        CAN_Router_Process(); // Gelen paketleri yönlendir ve zaman aşımı denetle

        uint32_t now = HAL_GetTick();
        if ((now - last_tx_tick) >= 100U)
        {
            last_tx_tick = now;

            if (CAN_Router_IsAlive(DEV_BMS))
            {
                uint8_t cmd[2] = { 0x01U, 0x00U };
                (void)CAN_Router_Send(0x300U, cmd, 2U); // BMS aktifse komut gönder
            }
        }
    }
}
```