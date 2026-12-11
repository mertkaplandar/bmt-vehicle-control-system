# STM32F407 HMI Ekran Haberleşme Katmanı (`HMI_Display`) Kullanım Kılavuzu

Bu doküman, `HMI_Display` haberleşme katmanının `main.c` içerisinde **polling (sürekli yoklama) yapmadan**, kesme ve callback tabanlı bir mimariyle nasıl kullanılacağını açıklar.

## 1. Genel Mimari ve Çalışma Mantığı

`HMI_Display` katmanı, alt seviye `UART_Driver` (`UartRaw_*`) sürücüsü üzerine inşa edilmiş **non-blocking (bloklamayan)** bir haberleşme protokolüdür:

* **Veri Gönderimi (MCU** $\rightarrow$ **Ekran / TX):** Varsayılan olarak 500 ms'de bir (`HMI_TX_PERIOD_MS`) araç telemetri verilerini `<speed,voltage,current,temp,charge_power,insulation,gear>` formatında gönderir.
* **Veri Alımı (Ekran** $\rightarrow$ **MCU / RX):** Ekrandan gelen `$<battery_pct,hydrogen_pct>$` formatındaki paketleri ayrıştırır ve geçerli paket oluştuğunda kayıtlı callback fonksiyonunu tetikler.

---

## 2. Tam `main.c` Örnek Kodu

```c
#include "HMI_Display.h"
#include <stdbool.h>

extern UART_HandleTypeDef huart2; /* CubeMX tarafindan tanimlanan UART handle */

static volatile uint8_t g_bat_pct  = 0U;    /* Callback ile alinan son batarya yuzdesi */
static volatile uint8_t g_h2_pct   = 0U;    /* Callback ile alinan son hidrojen yuzdesi */
static volatile bool    g_rx_ready = false; /* Yeni ekran verisi geldigini belirten bayrak */

static HMI_TxData_t s_tx_data = {           /* Ekrana gonderilecek arac verileri */
    .speed = 0.0f,
    .battery_voltage = 385.0f,
    .battery_current = 0.0f,
    .battery_temperature = 25.0f,
    .charge_power = 0.0f,
    .insulation_res = 800.0f,
    .gear = 'N'
};

static void OnHmiRx(const HMI_RxData_t *rx_data, void *ctx) /* Gecerli paket gelince tetiklenen alim callback'i */
{
    (void)ctx;
    g_bat_pct  = rx_data->battery_pct;  /* Batarya yuzdesini kaydet */
    g_h2_pct   = rx_data->hydrogen_pct; /* Hidrojen yuzdesini kaydet */
    g_rx_ready = true;                  /* Ana donguye yeni veri geldigini bildir */
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart) /* UART gonderim tamamlandi callback'i */
{
    if (huart->Instance == huart2.Instance)
    {
        HMI_Display_TxCpltCallback(huart); /* Surucu TX callback'ini cagir */
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart) /* UART hata callback'i */
{
    if (huart->Instance == huart2.Instance)
    {
        HMI_Display_ErrorCallback(huart); /* Surucu hata callback'ini cagir */
    }
}

int main(void)
{
    HAL_Init();            /* HAL kutuphanesini baslat */
    SystemClock_Config();  /* Sistem saatini ayarla */
    MX_USART2_UART_Init(); /* USART2 cevresel birimini baslat */

    if (!HMI_Display_Init(&huart2)) /* HMI haberlesme katmanini baslat */
    {
        Error_Handler();
    }

    HMI_Display_SetRxCallback(OnHmiRx, NULL); /* Polling yerine callback ile alimi kaydet */
    HMI_Display_SetTxData(&s_tx_data);        /* Ilk gonderim verisini surucuye aktar */

    while (1)
    {
        /* Ornek: Arac verilerini guncelleyip surucuye aktar (500 ms'de bir gonderilecek) */
        // s_tx_data.speed = 45.0f;
        // s_tx_data.gear  = 'D';
        // HMI_Display_SetTxData(&s_tx_data);

        HMI_Display_Process(); /* RX verisini ayristir ve 500 ms dolduysa guncel veriyi gonder */

        if (g_rx_ready) /* Yeni paket geldiyse bir kez isle */
        {
            g_rx_ready = false;         /* Bayragi temizle */
            uint8_t bat = g_bat_pct;    /* Gelen batarya degerini al */
            uint8_t h2  = g_h2_pct;     /* Gelen hidrojen degerini al */
            (void)bat;
            (void)h2;
        }
    }
}
```

---

## 3. Kod Bloklarının Açıklaması

### 3.1. Global Değişkenler ve Veri Yapıları

* `huart2`: CubeMX tarafından yapılandırılan fiziksel UART donanım tutamacıdır.
* `g_bat_pct` ve `g_h2_pct`: Ekrandan gelen son geçerli batarya ve hidrojen doluluk yüzdelerini tutar.
* `g_rx_ready`: Ana döngüde sürekli okuma (`HMI_Display_GetRxData`) yapmak yerine, yalnızca yeni bir paket geldiğinde `true` olan olay bayrağıdır.
* `s_tx_data`: Uygulama tarafında tutulan araç telemetri verileri yapısıdır.

### 3.2. Veri Alma Callback Fonksiyonu (`OnHmiRx`)

* `HMI_Display_Process()` gelen byte'ları işleyip geçerli bir çerçeve (`$...>` formatında ve `0-100` aralığında iki değer) tamamladığında bu fonksiyon otomatik olarak tetiklenir.
* Gelen değerleri global değişkenlere kopyalar ve `g_rx_ready` bayrağını `true` yapar.
* **Not:** Callback içerisinde bloklayıcı veya uzun süren işlemler yapılmamalıdır.

### 3.3. HAL Kesme Callback Bağlantıları

* Alt seviye UART sürücüsünün non-blocking TX tamamlama ve hata kurtarma mekanizmalarının çalışabilmesi için HAL callback'lerinin `HMI_Display` katmanına yönlendirilmesi gerekir.
* Ayrıca `stm32f4xx_it.c` dosyasındaki `USART2_IRQHandler()` fonksiyonu içerisine `HMI_Display_IRQHandler();` çağrısı eklenmelidir.

### 3.4. Başlatma ve Ana Döngü (`main`)

1. **Başlatma Aşaması:** `HMI_Display_Init(&huart2)` ile katman ve alt UART sürücüsü başlatılır. Ardından `HMI_Display_SetRxCallback()` ile alım callback'i kaydedilir ve `HMI_Display_SetTxData(&s_tx_data)` ile ilk TX verisi sürücüye yüklenir.
2. **Veri Güncelleme (TX):** `main.c` içindeki `s_tx_data` yapısı sürücünün iç kopyasından bağımsızdır. Bu nedenle `s_tx_data` alanları değiştirildikten sonra mutlaka `HMI_Display_SetTxData(&s_tx_data)` çağrılarak güncel veriler sürücü tamponuna aktarılmalıdır.
3. **Ana Döngü (`while (1)`):**
   * `HMI_Display_Process()`: Gelen RX byte'larını ayrıştırır ve `500 ms` periyodu dolduğunda sürücüye aktarılmış en son veriyi ekrana gönderir. *(Süre dolmadan anında gönderim gerekirse `HMI_Display_SendNow()` kullanılabilir.)*
   * `if (g_rx_ready)`: Sürekli okuma fonksiyonu çağırmak yerine yalnızca yeni paket geldiğinde bloğa girer, bayrağı sıfırlar ve veriyi uygulama içinde kullanır.

---

## 4. Entegrasyon Kontrol Listesi

Projenizde bu kodun sorunsuz çalışması için aşağıdaki adımları doğrulayın:

* [ ] CubeMX üzerinde ilgili UART biriminin **Global Interrupt** ayarı etkinleştirildi.
* [ ] `stm32f4xx_it.c` içerisindeki `USARTx_IRQHandler` fonksiyonuna `HMI_Display_IRQHandler()` eklendi.
* [ ] `HAL_UART_TxCpltCallback` ve `HAL_UART_ErrorCallback` yönlendirmeleri projeye dahil edildi.
* [ ] `s_tx_data` güncellendikten sonra `HMI_Display_SetTxData(&s_tx_data)` çağrılıyor.
* [ ] Ana döngü (`while (1)`) içerisinde `HAL_Delay()` gibi uzun süreli bloklayıcı fonksiyonlar kullanılmıyor (`HMI_Display_Process()` sık çağrılmalıdır).