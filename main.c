#include <msp430fr4133.h>
#include <stdint.h>

#define RX_BUF_SZ 80

static volatile char rx_line[RX_BUF_SZ];
static volatile uint8_t rx_i = 0;
static volatile uint8_t line_ready = 0;

/* LCD pozisyonları (senin çalıştırdığın map ile aynı) */
#define POS1 4   // A1
#define POS2 6   // A2
#define POS3 8   // A3
#define POS4 10  // A4
#define POS5 2   // A5
#define POS6 18  // A6

static const uint8_t lcd_pos_base[6] = { POS1, POS2, POS3, POS4, POS5, POS6 };

/* TI örneğindeki digit LUT */
static const uint8_t digit[10] = {
    0xFC, //0
    0x60, //1
    0xDB, //2
    0xF3, //3
    0x67, //4
    0xB7, //5
    0xBF, //6
    0xE4, //7
    0xFF, //8
    0xF7  //9
};

/* Basit 7-seg karakter map (sınırlı) */
#define SEG_A 0x80
#define SEG_B 0x40
#define SEG_C 0x20
#define SEG_D 0x10
#define SEG_E 0x08
#define SEG_F 0x04
#define SEG_G 0x03   // orta çizgi (bu LCD’de 2 bit)

static uint8_t seg_for_char(char c)
{
    /* Rakamlar */
    if (c >= '0' && c <= '9') return digit[(uint8_t)(c - '0')];

    /* küçük harfi büyüğe çevir */
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');

    switch (c) {
        /* Harfler (yaklaşık 7-seg font) */
        case 'A': return (SEG_A|SEG_B|SEG_C|SEG_E|SEG_F|SEG_G);              // A
        case 'B': return (SEG_C|SEG_D|SEG_E|SEG_F|SEG_G);                    // b
        case 'C': return (SEG_A|SEG_D|SEG_E|SEG_F);                          // C
        case 'D': return (SEG_B|SEG_C|SEG_D|SEG_E|SEG_G);                    // d
        case 'E': return (SEG_A|SEG_D|SEG_E|SEG_F|SEG_G);                    // E
        case 'F': return (SEG_A|SEG_E|SEG_F|SEG_G);                          // F
        case 'G': return digit[6];                                           // 6 gibi (G)
        case 'H': return (SEG_B|SEG_C|SEG_E|SEG_F|SEG_G);                    // H
        case 'I': return (SEG_B|SEG_C);                                      // I (1 gibi)
        case 'J': return (SEG_B|SEG_C|SEG_D|SEG_E);                          // J
        case 'K': return (SEG_B|SEG_C|SEG_E|SEG_F|SEG_G);                    // K -> H gibi
        case 'L': return (SEG_D|SEG_E|SEG_F);                                // L
        case 'M': return (SEG_A|SEG_B|SEG_C|SEG_E|SEG_F);                    // M -> "A"ya yakın
        case 'N': return (SEG_C|SEG_E|SEG_G);                                // n
        case 'O': return digit[0];                                           // O -> 0 gibi
        case 'P': return (SEG_A|SEG_B|SEG_E|SEG_F|SEG_G);                    // P
        case 'Q': return digit[9];                                           // Q -> 9 gibi
        case 'R': return (SEG_E|SEG_G);                                      // r
        case 'S': return digit[5];                                           // S -> 5 gibi
        case 'T': return (SEG_D|SEG_E|SEG_F|SEG_G);                          // t
        case 'U': return (SEG_B|SEG_C|SEG_D|SEG_E|SEG_F);                    // U
        case 'V': return (SEG_B|SEG_C|SEG_D|SEG_E|SEG_F);                    // V -> U gibi
        case 'W': return (SEG_B|SEG_C|SEG_D|SEG_E|SEG_F);                    // W -> U gibi
        case 'X': return (SEG_B|SEG_C|SEG_E|SEG_F|SEG_G);                    // X -> H gibi
        case 'Y': return (SEG_B|SEG_C|SEG_D|SEG_F|SEG_G);                    // Y
        case 'Z': return digit[2];                                           // Z -> 2 gibi

        /* Semboller */
        case '-': return SEG_G;
        case '_': return SEG_D;
        case ' ': return 0x00;

        default:  return 0x00;
    }
}

static void lcd_put_char_at(uint8_t pos /*0..5*/, char c)
{
    uint8_t base = lcd_pos_base[pos];
    LCDMEM[base]     = seg_for_char(c);
    LCDMEM[base + 1] = 0x00;
}

static void lcd_show_6(const char *s)
{
    uint8_t i;
    for (i = 0; i < 6; i++) {
        char c = (s && s[i]) ? s[i] : ' ';
        lcd_put_char_at(i, c);
    }
}

static uint8_t str_len(const char *s)
{
    uint8_t n = 0;
    if (!s) return 0;
    while (*s && n < 250) { n++; s++; }
    return n;
}

static void delay_cycles(unsigned long c)
{
    while (c--) __no_operation();
}

/* LCD init (senin çalışan 123456 init’inle aynı çizgi) */
static void lcd_init(void)
{
    /* (TI örneği gibi) portları output low */
    P1OUT = P2OUT = P3OUT = P4OUT = P5OUT = P6OUT = P7OUT = P8OUT = 0x00;
    P1DIR = P2DIR = P3DIR = P4DIR = P5DIR = P6DIR = P7DIR = 0xFF;
    P8DIR = 0x0F;

    /* GPIO kilidini aç */
    PM5CTL0 &= ~LOCKLPM5;

    /* LCD pinlerini seç */
    SYSCFG2 |= LCDPCTL;
    LCDPCTL0 = 0xFFFF;
    LCDPCTL1 = 0x07FF;
    LCDPCTL2 = 0x00F0;

    /* LCD clock: VLO, /4, 4-mux, low power */
    LCDCTL0 = LCDSSEL__VLOCLK | LCDDIV__4 | LCD4MUX | LCDLP;

    /* Charge pump açık, VLCD = VCC */
    LCDVCTL = LCDCPEN | LCDSELVDD |
              (LCDCPFSEL0 | LCDCPFSEL1 | LCDCPFSEL2 | LCDCPFSEL3);

    /* LCD memory clear */
    LCDMEMCTL |= LCDCLRM;

    /* COM/SEG ayarı */
    LCDCSSEL0 = 0x000F;
    LCDCSSEL1 = 0x0000;
    LCDCSSEL2 = 0x0000;
    LCDM0 = 0x21;
    LCDM1 = 0x84;

    /* LCD ON */
    LCDCTL0 |= LCDON;
}

/* UART init: UCA0, 9600 baud, SMCLK varsayılan ~1MHz kabul */
static void uart_init_9600(void)
{
    /* P1.0 TX, P1.1 RX modül fonksiyonu */
    P1SEL0 |= (BIT0 | BIT1);

    /* RX input, TX output (güvenli) */
    P1DIR |= BIT0;
    P1DIR &= (uint8_t)~BIT1;

    UCA0CTLW0 = UCSWRST;           /* reset */
    UCA0CTLW0 |= UCSSEL__SMCLK;    /* SMCLK */

    /* 1MHz/9600 için yaygın ayar */
    UCA0BRW = 6;
    UCA0MCTLW = 0x2081;

    UCA0CTLW0 &= (uint16_t)~UCSWRST;
    UCA0IE |= UCRXIE;
}

/* UART RX ISR */
#pragma vector=USCI_A0_VECTOR
__interrupt void USCI_A0_ISR(void)
{
    if (UCA0IFG & UCRXIFG) {
        char c = (char)UCA0RXBUF;

        if (!line_ready) {
            if (c == '\r') {
                /* ignore */
            } else if (c == '\n') {
                rx_line[rx_i] = '\0';
                line_ready = 1;
                rx_i = 0;
            } else {
                if (rx_i < (RX_BUF_SZ - 1)) {
                    rx_line[rx_i++] = c;
                } else {
                    rx_i = 0; /* taşarsa sıfırla */
                }
            }
        }
    }
}

int main(void)
{
    uint8_t len, ofs, i;
    char window[7];

    WDTCTL = WDTPW | WDTHOLD;

    lcd_init();
    uart_init_9600();

    __bis_SR_register(GIE);

    /* Başlangıç testi: LCD kesin görünsün diye rakam kullanalım */
    lcd_show_6("000000");

    while (1) {
        if (line_ready) {
            line_ready = 0;

            len = str_len((const char*)rx_line);
            if (len == 0) {
                lcd_show_6("      ");
                continue;
            }

            /* <=6 ise direkt bas */
            if (len <= 6) {
                lcd_show_6((const char*)rx_line);
            } else {
                /* scroll */
                for (ofs = 0; ofs <= len; ofs++) {
                    for (i = 0; i < 6; i++) {
                        uint8_t idx = (uint8_t)(ofs + i);
                        window[i] = (idx < len) ? rx_line[idx] : ' ';
                    }
                    window[6] = '\0';
                    lcd_show_6(window);

                    delay_cycles(300000); /* hız: istersen değiştir */
                }
            }
        }

        /* idle */
        delay_cycles(20000);
    }
}
