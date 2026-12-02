/* Testes automaticos (semanas 1 e 2).
 *   make teste              -> roda todos os testes
 *   ./testes --hash a.bmp   -> imprime dimensoes e CRC-32 dos pixels RGB
 *                              (usado para comparar com outra ferramenta) */
#include "bits.h"
#include "aleatorio.h"
#include "arquivo.h"
#include "checksum.h"
#include "cifra.h"
#include "imagem.h"
#include "metricas.h"
#include "pacote.h"
#include "rastreio.h"
#include "registro.h"
#include "selo.h"
#include "sha256.h"
#include "stego.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int total = 0, falhas = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        total++;                                                             \
        if (!(cond)) {                                                       \
            falhas++;                                                        \
            printf("  FALHOU (linha %d): %s\n", __LINE__, #cond);            \
        }                                                                    \
    } while (0)

/* ---------- utilidades ------------------------------------------------- */

static Imagem *imagem_aleatoria(int largura, int altura, unsigned semente)
{
    Imagem *img = criar_imagem(largura, altura);
    if (img == NULL)
        return NULL;
    unsigned estado = semente;
    size_t n = imagem_total_canais(img);
    for (size_t i = 0; i < n; i++) {
        estado = estado * 1103515245u + 12345u;
        *imagem_canal(img, i) = (unsigned char)(estado >> 16);
    }
    return img;
}

static long tamanho_do_arquivo(const char *caminho)
{
    FILE *f = fopen(caminho, "rb");
    if (f == NULL)
        return -1;
    fseek(f, 0, SEEK_END);
    long t = ftell(f);
    fclose(f);
    return t;
}

static int escrever_arquivo(const char *caminho, const unsigned char *dados, size_t n)
{
    FILE *f = fopen(caminho, "wb");
    if (f == NULL)
        return 0;
    size_t escrito = fwrite(dados, 1, n, f);
    return fclose(f) == 0 && escrito == n;
}

/* Monta na mao um BMP 2x2 para testar a ordem das linhas. */
static void montar_bmp_2x2(unsigned char buf[70], int altura_assinada)
{
    memset(buf, 0, 70);
    buf[0] = 'B'; buf[1] = 'M';
    escrever_u32_le(buf + 2, 70);
    escrever_u32_le(buf + 10, 54);
    escrever_u32_le(buf + 14, 40);
    escrever_u32_le(buf + 18, 2);
    escrever_u32_le(buf + 22, (uint32_t)altura_assinada);
    escrever_u16_le(buf + 26, 1);
    escrever_u16_le(buf + 28, 24);
    /* Primeira linha do ARQUIVO: bytes B,G,R de dois pixels + 2 de preenchimento */
    unsigned char l1[8] = { 1, 2, 3,  4, 5, 6,  0, 0 };
    unsigned char l2[8] = { 7, 8, 9,  10, 11, 12, 0, 0 };
    memcpy(buf + 54, l1, 8);
    memcpy(buf + 62, l2, 8);
}

/* ---------- testes ----------------------------------------------------- */

static void teste_bits(void)
{
    printf("[bits]\n");
    unsigned char le[4] = { 0x78, 0x56, 0x34, 0x12 };
    CHECK(ler_u32_le(le) == 0x12345678u);
    CHECK(ler_u16_le(le) == 0x5678u);
    unsigned char neg[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
    CHECK(ler_i32_le(neg) == -1);

    unsigned char saida[4];
    escrever_u32_le(saida, 0xDEADBEEFu);
    CHECK(saida[0] == 0xEF && saida[3] == 0xDE && ler_u32_le(saida) == 0xDEADBEEFu);
    escrever_u16_le(saida, 0xABCDu);
    CHECK(saida[0] == 0xCD && saida[1] == 0xAB);

    CHECK(gravar_lsb(0xFF, 0) == 0xFE);
    CHECK(gravar_lsb(0x00, 1) == 0x01);
    CHECK(gravar_lsb(0xAB, ler_lsb(0xAB)) == 0xAB);
    for (int v = 0; v < 256; v++) {
        CHECK(abs((int)gravar_lsb((unsigned char)v, 0) - v) <= 1);
        CHECK(abs((int)gravar_lsb((unsigned char)v, 1) - v) <= 1);
    }

    unsigned char b = 0xA5;                       /* 1010 0101 */
    int esperado[8] = { 1, 0, 1, 0, 0, 1, 0, 1 };
    int ok = 1;
    for (int i = 0; i < 8; i++)
        ok = ok && ler_bit_msb(&b, (size_t)i) == esperado[i];
    CHECK(ok);

    unsigned char alvo[2] = { 0, 0 };
    gravar_bit_msb(alvo, 0, 1);
    gravar_bit_msb(alvo, 15, 1);
    CHECK(alvo[0] == 0x80 && alvo[1] == 0x01);
    gravar_bit_msb(alvo, 0, 0);
    CHECK(alvo[0] == 0x00);
}

static void teste_crc(void)
{
    printf("[checksum]\n");
    CHECK(crc32_calcular((const unsigned char *)"123456789", 9) == 0xCBF43926u);
    CHECK(crc32_calcular((const unsigned char *)"", 0) == 0u);
    unsigned char a[3] = { 1, 2, 3 }, b[3] = { 1, 2, 4 };
    CHECK(crc32_calcular(a, 3) != crc32_calcular(b, 3));
}

static void teste_imagem_memoria(void)
{
    printf("[imagem: memoria e canais]\n");
    CHECK(criar_imagem(0, 5) == NULL);
    CHECK(criar_imagem(5, -1) == NULL);
    liberar_imagem(NULL);                         /* nao pode quebrar */

    Imagem *img = criar_imagem(3, 2);
    CHECK(img != NULL);
    if (img == NULL)
        return;
    CHECK(imagem_total_canais(img) == 18);

    Pixel *p = &img->pixels[1][2];                /* ultimo pixel */
    p->r = 10; p->g = 20; p->b = 30;
    CHECK(*imagem_canal(img, 15) == 10);          /* pixel 5: canais 15,16,17 = R,G,B */
    CHECK(*imagem_canal(img, 16) == 20);
    CHECK(*imagem_canal(img, 17) == 30);
    img->pixels[0][1].g = 99;                     /* pixel 1: canais 3,4,5 */
    CHECK(*imagem_canal(img, 4) == 99);

    Imagem *copia = clonar_imagem(img);
    CHECK(copia != NULL);
    if (copia != NULL) {
        int dm = -1;
        CHECK(imagem_comparar(img, copia, &dm) == 0 && dm == 0);
        copia->pixels[0][0].r = 7;                /* copia e profunda: original nao muda */
        CHECK(img->pixels[0][0].r == 0);
        CHECK(imagem_comparar(img, copia, &dm) == 1 && dm == 7);
    }
    Imagem *outra = criar_imagem(2, 2);
    CHECK(imagem_comparar(img, outra, NULL) == (size_t)-1);
    liberar_imagem(outra);
    liberar_imagem(copia);
    liberar_imagem(img);
}

static void teste_bmp_ida_e_volta(void)
{
    printf("[imagem: BMP ida e volta]\n");
    const int larguras[] = { 1, 2, 3, 4, 5, 63, 64, 65 };
    const int alturas[] = { 1, 7 };
    const char *arq = "tmp_teste_ida_volta.bmp";

    for (size_t i = 0; i < sizeof larguras / sizeof *larguras; i++) {
        for (size_t j = 0; j < sizeof alturas / sizeof *alturas; j++) {
            int w = larguras[i], h = alturas[j];
            Imagem *a = imagem_aleatoria(w, h, (unsigned)(w * 31 + h));
            CHECK(a != NULL && salvar_bmp(a, arq) == 0);

            long linha = ((w * 3 + 3) / 4) * 4;
            CHECK(tamanho_do_arquivo(arq) == 54 + linha * h);

            Imagem *b = carregar_bmp(arq);
            CHECK(b != NULL);
            if (a != NULL && b != NULL) {
                int dm = -1;
                CHECK(b->largura == w && b->altura == h);
                CHECK(imagem_comparar(a, b, &dm) == 0 && dm == 0);
            }
            liberar_imagem(a);
            liberar_imagem(b);
        }
    }
    remove(arq);
}

static void teste_bmp_ordem_das_linhas(void)
{
    printf("[imagem: ordem das linhas e BGR]\n");
    unsigned char buf[70];
    const char *arq = "tmp_teste_2x2.bmp";

    montar_bmp_2x2(buf, 2);                       /* altura positiva: de baixo para cima */
    CHECK(escrever_arquivo(arq, buf, sizeof buf));
    Imagem *img = carregar_bmp(arq);
    CHECK(img != NULL);
    if (img != NULL) {
        /* 1a linha do arquivo = linha de baixo (y = 1) */
        CHECK(img->pixels[1][0].b == 1 && img->pixels[1][0].g == 2 && img->pixels[1][0].r == 3);
        CHECK(img->pixels[0][1].b == 10 && img->pixels[0][1].r == 12);
        liberar_imagem(img);
    }

    montar_bmp_2x2(buf, -2);                      /* altura negativa: de cima para baixo */
    CHECK(escrever_arquivo(arq, buf, sizeof buf));
    img = carregar_bmp(arq);
    CHECK(img != NULL);
    if (img != NULL) {
        CHECK(img->pixels[0][0].b == 1 && img->pixels[0][0].r == 3);
        CHECK(img->pixels[1][1].b == 10 && img->pixels[1][1].r == 12);
        liberar_imagem(img);
    }
    remove(arq);
}

static void teste_bmp_entradas_invalidas(void)
{
    printf("[imagem: arquivos invalidos] (as mensagens de erro abaixo sao esperadas)\n");
    unsigned char buf[70];
    const char *arq = "tmp_teste_invalido.bmp";

    CHECK(carregar_bmp("nao_existe_mesmo.bmp") == NULL);

    const unsigned char texto[] = "isto nao e um bmp, e so um texto bem comprido para passar de 54 bytes.";
    CHECK(escrever_arquivo(arq, texto, sizeof texto));
    CHECK(carregar_bmp(arq) == NULL);

    montar_bmp_2x2(buf, 2);
    CHECK(escrever_arquivo(arq, buf, 30));        /* menor que o cabecalho */
    CHECK(carregar_bmp(arq) == NULL);
    CHECK(escrever_arquivo(arq, buf, 60));        /* pixels truncados */
    CHECK(carregar_bmp(arq) == NULL);

    montar_bmp_2x2(buf, 2);
    escrever_u16_le(buf + 28, 8);                 /* 8 bits por pixel */
    CHECK(escrever_arquivo(arq, buf, sizeof buf) && carregar_bmp(arq) == NULL);

    montar_bmp_2x2(buf, 2);
    escrever_u32_le(buf + 30, 1);                 /* compressao RLE */
    CHECK(escrever_arquivo(arq, buf, sizeof buf) && carregar_bmp(arq) == NULL);

    montar_bmp_2x2(buf, 2);
    escrever_u32_le(buf + 18, 2000000000u);       /* cabecalho mentiroso: largura enorme */
    CHECK(escrever_arquivo(arq, buf, sizeof buf) && carregar_bmp(arq) == NULL);

    montar_bmp_2x2(buf, 0);                       /* altura zero */
    CHECK(escrever_arquivo(arq, buf, sizeof buf) && carregar_bmp(arq) == NULL);

    CHECK(salvar_bmp(NULL, arq) == -1);
    Imagem *img = criar_imagem(2, 2);
    CHECK(salvar_bmp(img, "pasta_que_nao_existe/x.bmp") == -1);
    liberar_imagem(img);
    remove(arq);
}

static void teste_pacote(void)
{
    printf("[pacote]\n");
    const unsigned char msg[] = "ola";
    Pacote *p = criar_pacote(TIPO_TEXTO, "nota.txt", msg, 3);
    CHECK(p != NULL);
    if (p == NULL)
        return;
    CHECK(p->cab.assinatura == ASSINATURA_PACOTE && p->cab.tamanho == 3);
    CHECK(p->dados[3] == '\0');
    CHECK(pacote_crc_confere(p));
    p->dados[0] ^= 1;
    CHECK(!pacote_crc_confere(p));                /* adulterar quebra o CRC */
    p->dados[0] ^= 1;

    memset(p->cab.sal, 0xAB, TAM_SAL);
    p->cab.flags = FLAG_CIFRADO | FLAG_ESPALHADO;
    unsigned char bytes[TAM_CABECALHO_SERIALIZADO];
    serializar_cabecalho(&p->cab, bytes);
    CHECK(bytes[0] == 'G' && bytes[1] == 'F' && bytes[2] == 'R' && bytes[3] == '1');

    Cabecalho lido;
    CHECK(desserializar_cabecalho(bytes, &lido) == 1);
    CHECK(lido.tipo == TIPO_TEXTO && lido.tamanho == 3 && lido.crc == p->cab.crc);
    CHECK(strcmp(lido.nome_arquivo, "nota.txt") == 0);
    CHECK(lido.sal[0] == 0xAB && lido.sal[TAM_SAL - 1] == 0xAB);
    CHECK(lido.flags == (FLAG_CIFRADO | FLAG_ESPALHADO) && lido.versao == VERSAO_PACOTE);
    CHECK(bytes[6] == 3 && bytes[19] == 3 && bytes[27] == 'n');   /* posicoes do layout v2 */

    bytes[0] = 'X';                               /* assinatura errada */
    CHECK(desserializar_cabecalho(bytes, &lido) == 0);

    memset(bytes + 27, 'A', TAM_NOME_ARQUIVO);    /* nome sem terminador vindo de fora */
    bytes[0] = 'G';
    CHECK(desserializar_cabecalho(bytes, &lido) == 1);
    CHECK(lido.nome_arquivo[TAM_NOME_ARQUIVO - 1] == '\0');
    liberar_pacote(p);

    CHECK(criar_pacote(TIPO_TEXTO, NULL, msg, (size_t)TAM_PAYLOAD_MAX + 1) == NULL);
    CHECK(criar_pacote(TIPO_TEXTO, NULL, NULL, 5) == NULL);
    Pacote *vazio = criar_pacote(TIPO_TEXTO, NULL, NULL, 0);
    CHECK(vazio != NULL && vazio->cab.tamanho == 0 && pacote_crc_confere(vazio));
    liberar_pacote(vazio);
    liberar_pacote(NULL);
}

static void teste_stego(void)
{
    printf("[stego]\n");

    /* capacidade */
    Imagem *pequena = criar_imagem(8, 8);                /* 192 canais = 24 bytes */
    CHECK(stego_capacidade_total(pequena) == 24);
    CHECK(stego_capacidade_payload(pequena) == 0);
    StatusExtracao st;
    CHECK(stego_extrair(pequena, &st) == NULL && st == EXTRACAO_SEM_MENSAGEM);
    Pacote *um = criar_pacote(TIPO_TEXTO, NULL, (const unsigned char *)"x", 1);
    printf("  (erro esperado abaixo)\n");
    CHECK(stego_embutir(pequena, um) == -1);
    liberar_pacote(um);
    liberar_imagem(pequena);

    Imagem *img = imagem_aleatoria(64, 64, 7);           /* 1536 bytes, 1446 de payload */
    Imagem *original = clonar_imagem(img);
    CHECK(img != NULL && original != NULL);
    if (img == NULL || original == NULL) {
        liberar_imagem(img);
        liberar_imagem(original);
        return;
    }
    CHECK(stego_capacidade_total(img) == 1536);
    CHECK(stego_capacidade_payload(img) == 1446);

    /* imagem sem mensagem (ruido aleatorio) */
    CHECK(stego_extrair(img, &st) == NULL && st == EXTRACAO_SEM_MENSAGEM);

    /* ida e volta com bytes binarios, inclusive zeros */
    unsigned char binario[300];
    for (int i = 0; i < 300; i++)
        binario[i] = (unsigned char)(i * 7);
    binario[10] = 0;
    Pacote *p = criar_pacote(TIPO_ARQUIVO, "dados.bin", binario, sizeof binario);
    CHECK(p != NULL && stego_embutir(img, p) == 0);
    Pacote *r = stego_extrair(img, &st);
    CHECK(r != NULL && st == EXTRACAO_OK);
    if (r != NULL) {
        CHECK(r->cab.tamanho == 300 && memcmp(r->dados, binario, 300) == 0);
        CHECK(strcmp(r->cab.nome_arquivo, "dados.bin") == 0 && r->cab.tipo == TIPO_ARQUIVO);
    }
    liberar_pacote(r);

    /* cada canal muda no maximo 1 */
    int dm = 0;
    size_t alterados = imagem_comparar(original, img, &dm);
    CHECK(alterados <= (size_t)(TAM_CABECALHO_SERIALIZADO + 300) * 8 && dm <= 1);

    /* adulterar um bit do payload -> CRC acusa */
    unsigned char *c = imagem_canal(img, (size_t)TAM_CABECALHO_SERIALIZADO * 8 + 5);
    *c ^= 1;
    CHECK(stego_extrair(img, &st) == NULL && st == EXTRACAO_CORROMPIDO);
    *c ^= 1;
    CHECK((r = stego_extrair(img, &st)) != NULL && st == EXTRACAO_OK);
    liberar_pacote(r);

    /* adulterar a assinatura -> "nenhuma mensagem" */
    c = imagem_canal(img, 3);
    *c ^= 1;
    CHECK(stego_extrair(img, &st) == NULL && st == EXTRACAO_SEM_MENSAGEM);
    *c ^= 1;

    /* cabecalho mentiroso: tamanho maior do que a imagem comporta */
    Pacote *falso = criar_pacote(TIPO_TEXTO, NULL, (const unsigned char *)"x", 1);
    falso->cab.tamanho = 5000000;
    unsigned char cab[TAM_CABECALHO_SERIALIZADO];
    serializar_cabecalho(&falso->cab, cab);
    for (size_t i = 0; i < sizeof cab * 8; i++) {
        unsigned char *canal = imagem_canal(img, i);
        *canal = gravar_lsb(*canal, ler_bit_msb(cab, i));
    }
    CHECK(stego_extrair(img, &st) == NULL && st == EXTRACAO_TAMANHO_INVALIDO);
    liberar_pacote(falso);
    liberar_pacote(p);

    /* limite exato da capacidade */
    Imagem *lim = clonar_imagem(original);
    unsigned char *grande = malloc(1447);
    memset(grande, 0x5A, 1447);
    Pacote *cabe = criar_pacote(TIPO_ARQUIVO, NULL, grande, 1446);
    Pacote *nao_cabe = criar_pacote(TIPO_ARQUIVO, NULL, grande, 1447);
    CHECK(stego_embutir(lim, cabe) == 0);
    r = stego_extrair(lim, &st);
    CHECK(r != NULL && r->cab.tamanho == 1446 && memcmp(r->dados, grande, 1446) == 0);
    liberar_pacote(r);
    printf("  (erro esperado abaixo)\n");
    CHECK(stego_embutir(lim, nao_cabe) == -1);
    liberar_pacote(cabe);
    liberar_pacote(nao_cabe);
    free(grande);
    liberar_imagem(lim);

    /* mensagem vazia (tamanho 0) tambem funciona */
    Pacote *zero = criar_pacote(TIPO_TEXTO, NULL, NULL, 0);
    Imagem *z = clonar_imagem(original);
    CHECK(stego_embutir(z, zero) == 0);
    r = stego_extrair(z, &st);
    CHECK(r != NULL && r->cab.tamanho == 0);
    liberar_pacote(r);
    liberar_pacote(zero);
    liberar_imagem(z);

    liberar_imagem(original);
    liberar_imagem(img);
}

static void teste_stego_via_arquivo(void)
{
    printf("[stego: ida e volta passando por um arquivo BMP]\n");
    const char *arq = "tmp_teste_stego.bmp";
    Imagem *img = imagem_aleatoria(65, 33, 99);          /* largura nao multipla de 4 */
    const char *texto = "Reuniao as 23h. Traga o pendrive.";
    Pacote *p = criar_pacote(TIPO_TEXTO, NULL, (const unsigned char *)texto, strlen(texto));
    CHECK(stego_embutir(img, p) == 0 && salvar_bmp(img, arq) == 0);
    liberar_imagem(img);
    liberar_pacote(p);

    Imagem *lida = carregar_bmp(arq);
    StatusExtracao st;
    Pacote *r = lida ? stego_extrair(lida, &st) : NULL;
    CHECK(r != NULL && strcmp((const char *)r->dados, texto) == 0);
    liberar_pacote(r);
    liberar_imagem(lida);
    remove(arq);
}


/* ======================= SEMANA 2 ======================================= */

/* Converte bytes em texto hexadecimal minusculo (buf precisa de 2n+1). */
static void para_hex(const unsigned char *b, size_t n, char *buf)
{
    for (size_t i = 0; i < n; i++)
        sprintf(buf + 2 * i, "%02x", b[i]);
}

static int hex_igual(const unsigned char *b, size_t n, const char *esperado)
{
    char buf[200];
    if (n * 2 + 1 > sizeof buf)
        return 0;
    para_hex(b, n, buf);
    return strcmp(buf, esperado) == 0;
}

static void teste_sha256(void)
{
    printf("[sha256, hmac, pbkdf2: vetores de teste publicados]\n");
    unsigned char h[TAM_SHA256];

    sha256((const unsigned char *)"", 0, h);
    CHECK(hex_igual(h, 32, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    sha256((const unsigned char *)"abc", 3, h);
    CHECK(hex_igual(h, 32, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

    /* 1.000.000 de 'a' em pedacos de tamanhos variados (testa o buffer de 64 bytes) */
    Sha256 c;
    sha256_iniciar(&c);
    unsigned char pedaco[1000];
    memset(pedaco, 'a', sizeof pedaco);
    for (int i = 0; i < 1000; i++)
        sha256_atualizar(&c, pedaco, sizeof pedaco);
    sha256_finalizar(&c, h);
    CHECK(hex_igual(h, 32, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));

    /* o mesmo texto picado em pedacos de 1, 7 e 63 bytes */
    const char *txt = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    sha256_iniciar(&c);
    sha256_atualizar(&c, (const unsigned char *)txt, 1);
    sha256_atualizar(&c, (const unsigned char *)txt + 1, 7);
    sha256_atualizar(&c, (const unsigned char *)txt + 8, strlen(txt) - 8);
    sha256_finalizar(&c, h);
    CHECK(hex_igual(h, 32, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));

    /* HMAC-SHA256, RFC 4231 caso 1 e caso 6 (chave maior que o bloco) */
    unsigned char chave[131];
    memset(chave, 0x0b, 20);
    HmacSha256 hm;
    hmac_sha256_iniciar(&hm, chave, 20);
    hmac_sha256_atualizar(&hm, (const unsigned char *)"Hi There", 8);
    hmac_sha256_finalizar(&hm, h);
    CHECK(hex_igual(h, 32, "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7"));
    memset(chave, 0xaa, 131);
    const char *msg6 = "Test Using Larger Than Block-Size Key - Hash Key First";
    hmac_sha256_iniciar(&hm, chave, 131);
    hmac_sha256_atualizar(&hm, (const unsigned char *)msg6, strlen(msg6));
    hmac_sha256_finalizar(&hm, h);
    CHECK(hex_igual(h, 32, "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54"));

    /* PBKDF2-HMAC-SHA256: entradas "password"/"salt" (as da RFC 6070), com SHA-256;
     * sao os vetores publicos mais usados (nao ha um conjunto oficial para SHA-256) */
    unsigned char saida[40];
    CHECK(pbkdf2_hmac_sha256((const unsigned char *)"password", 8, (const unsigned char *)"salt", 4,
                             1, saida, 32) == 0);
    CHECK(hex_igual(saida, 32, "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b"));
    CHECK(pbkdf2_hmac_sha256((const unsigned char *)"password", 8, (const unsigned char *)"salt", 4,
                             2, saida, 32) == 0);
    CHECK(hex_igual(saida, 32, "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43"));
    CHECK(pbkdf2_hmac_sha256((const unsigned char *)"password", 8, (const unsigned char *)"salt", 4,
                             4096, saida, 32) == 0);
    CHECK(hex_igual(saida, 32, "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a"));
    /* saida maior que um bloco (40 bytes = 2 blocos) */
    CHECK(pbkdf2_hmac_sha256((const unsigned char *)"passwordPASSWORDpassword", 24,
                             (const unsigned char *)"saltSALTsaltSALTsaltSALTsaltSALTsalt", 36,
                             4096, saida, 40) == 0);
    CHECK(hex_igual(saida, 40, "348c89dbcbd32b2f32d814b8116e84cf2b17347ebc1800181c4e2a1fb8dd53e1c635518c7dac47e9"));
}

static void teste_chacha(void)
{
    printf("[chacha20: RFC 8439 e gerador de posicoes]\n");
    unsigned char chave[32], nonce[12] = {0, 0, 0, 0, 0, 0, 0, 0x4a, 0, 0, 0, 0};
    for (int i = 0; i < 32; i++)
        chave[i] = (unsigned char)i;
    const char *claro = "Ladies and Gentlemen of the class of '99: If I could offer you only one "
                        "tip for the future, sunscreen would be it.";
    size_t n = strlen(claro);
    unsigned char cifrado[200], volta[200];

    chacha20_xor(chave, nonce, 1, (const unsigned char *)claro, cifrado, n);
    CHECK(n == 114);
    CHECK(hex_igual(cifrado, 16, "6e2e359a2568f98041ba0728dd0d6981"));
    chacha20_xor(chave, nonce, 1, cifrado, volta, n);       /* decifrar = cifrar de novo */
    CHECK(memcmp(volta, claro, n) == 0);

    /* bloco unico, RFC 8439 2.3.2 */
    unsigned char nonce2[12] = {0, 0, 0, 9, 0, 0, 0, 0x4a, 0, 0, 0, 0};
    unsigned char bloco[64];
    chacha20_bloco(chave, 1, nonce2, bloco);
    CHECK(hex_igual(bloco, 16, "10f1e7e4d13b5915500fdd1fa32071c4"));

    /* gerador_abaixo: sempre dentro do limite e deterministico */
    GeradorPseudo g1, g2;
    gerador_iniciar(&g1, chave, nonce);
    gerador_iniciar(&g2, chave, nonce);
    int ok = 1, iguais = 1, vistos[7] = {0};
    for (int i = 0; i < 7000; i++) {
        uint32_t a = gerador_abaixo(&g1, 7), b = gerador_abaixo(&g2, 7);
        if (a >= 7)
            ok = 0;
        else
            vistos[a]++;
        if (a != b)
            iguais = 0;
    }
    CHECK(ok && iguais);
    int uniforme = 1;
    for (int i = 0; i < 7; i++)
        if (vistos[i] < 800 || vistos[i] > 1200)
            uniforme = 0;
    CHECK(uniforme);                                   /* ~1000 cada: sem vies grosseiro */
    CHECK(gerador_abaixo(&g1, 1) == 0);
}

/* Caminhos com mais de 260 caracteres: o Windows so os aceita no formato
 * estendido \\?\C:\... (arquivo.c cuida disso). Cria pastas aninhadas com nomes
 * longos e acentos, grava e le uma imagem e um arquivo la dentro e apaga tudo no fim. */
static void teste_caminho_longo(void)
{
    printf("[caminhos longos]\n");
    const char *nivel = "pasta com um nome bem comprido e acentua\xC3\xA7\xC3\xA3o para passar do limite";
    char pastas[5][1024];
    char pasta_atual[1024];
    arquivo_pasta_atual(pasta_atual, sizeof pasta_atual);

    /* cada nivel = o anterior + "/<nivel> i", montado num buffer so e copiado */
    char montado[1024] = "tmp_caminho_longo_teste";
    snprintf(pastas[0], sizeof pastas[0], "%s", montado);
    for (int i = 1; i < 5; i++) {
        size_t usado = strlen(montado);
        snprintf(montado + usado, sizeof montado - usado, "/%s %d", nivel, i);
        snprintf(pastas[i], sizeof pastas[i], "%s", montado);
    }
    int criou = 1;
    for (int i = 0; i < 5; i++)
        criou = criou && arquivo_criar_pasta(pastas[i]) == 0;
    CHECK(criou);

    char arq_img[1100], arq_txt[1100];
    snprintf(arq_img, sizeof arq_img, "%s/imagem de teste.bmp", pastas[4]);
    snprintf(arq_txt, sizeof arq_txt, "%s/texto.txt", pastas[4]);
    CHECK(strlen(pasta_atual) + 1 + strlen(arq_img) > 300);   /* passa mesmo do limite */

    Imagem *img = imagem_aleatoria(20, 10, 7);
    CHECK(salvar_bmp(img, arq_img) == 0);
    CHECK(arquivo_existe(arq_img));
    Imagem *lida = carregar_bmp(arq_img);
    int dm = -1;
    CHECK(lida != NULL && imagem_comparar(img, lida, &dm) == 0);
    CHECK(lida != NULL && strcmp(lida->meta.nome, arq_img) == 0);   /* o nome nao e cortado */

    CHECK(arquivo_gravar(arq_txt, (const unsigned char *)"ola", 3) == 0);
    size_t n = 0;
    unsigned char *volta = arquivo_ler_tudo(arq_txt, 100, &n);
    CHECK(volta != NULL && n == 3 && memcmp(volta, "ola", 3) == 0);
    free(volta);

    /* apaga tudo, de dentro para fora (uma pasta so sai quando esta vazia) */
    CHECK(arquivo_remover(arq_txt) == 0 && !arquivo_existe(arq_txt));
    CHECK(arquivo_remover(arq_img) == 0);
    int apagou = 1;
    for (int i = 4; i >= 0; i--)
        apagou = apagou && arquivo_remover(pastas[i]) == 0;
    CHECK(apagou);
    liberar_imagem(lida);
    liberar_imagem(img);
}

static void teste_aleatorio_e_arquivo(void)
{
    printf("[aleatorio, arquivo, registro]\n");
    unsigned char a[16], b[16];
    bytes_aleatorios(a, sizeof a);
    bytes_aleatorios(b, sizeof b);
    CHECK(memcmp(a, b, sizeof a) != 0);                /* chance de falso alarme: 2^-128 */

    char nome[64];
    arquivo_sanitizar_nome("../../etc/passwd", nome, sizeof nome);
    CHECK(strchr(nome, '/') == NULL && strstr(nome, "..") == NULL);
    arquivo_sanitizar_nome("Relat\xC3\xB3rio Jo\xC3\xA3o (final).pdf", nome, sizeof nome);
    CHECK(strcmp(nome, "Relatorio_Joao_final_.pdf") == 0 || strcmp(nome, "Relatorio_Joao_final.pdf") == 0);
    arquivo_sanitizar_nome("C:\\Windows\\sys.ini", nome, sizeof nome);
    CHECK(strchr(nome, '\\') == NULL && strchr(nome, ':') == NULL);
    arquivo_sanitizar_nome("", nome, sizeof nome);
    CHECK(strcmp(nome, "arquivo") == 0);
    arquivo_sanitizar_nome("...", nome, sizeof nome);
    CHECK(strcmp(nome, "arquivo") == 0);
    arquivo_sanitizar_nome("CON.txt", nome, sizeof nome);
    CHECK(strcmp(nome, "_CON.txt") == 0);
    arquivo_sanitizar_nome("nome muito comprido muito comprido", nome, 8);
    CHECK(strlen(nome) <= 7 && nome[0] != '\0');
    CHECK(strcmp(arquivo_nome_base("a/b\\c.txt"), "c.txt") == 0);

    /* caminho livre: nao sobrescreve o que ja existe */
    char livre[128];
    const char *ocupado = "tmp_teste_livre.txt";
    arquivo_caminho_livre(".", ocupado, livre, sizeof livre);
    CHECK(strcmp(livre, "./tmp_teste_livre.txt") == 0);
    CHECK(escrever_arquivo(ocupado, (const unsigned char *)"x", 1));
    arquivo_caminho_livre(".", ocupado, livre, sizeof livre);
    CHECK(strcmp(livre, "./1_tmp_teste_livre.txt") == 0);
    FILE *aberto = arquivo_abrir(ocupado, "rb");
    CHECK(aberto != NULL);
    if (aberto != NULL)
        fclose(aberto);
    CHECK(arquivo_abrir("nao_existe_mesmo.xyz", "rb") == NULL);
    remove(ocupado);

    const char *arq = "tmp_teste_arquivo.bin";
    unsigned char dados[300];
    for (int i = 0; i < 300; i++)
        dados[i] = (unsigned char)(i * 7);
    size_t n = 0;
    CHECK(arquivo_gravar(arq, dados, sizeof dados) == 0 && arquivo_existe(arq));
    unsigned char *lido = arquivo_ler_tudo(arq, 1000, &n);
    CHECK(lido != NULL && n == 300 && memcmp(lido, dados, 300) == 0 && lido[300] == 0);
    free(lido);
    CHECK(arquivo_ler_tudo(arq, 299, &n) == NULL);     /* acima do limite */
    CHECK(arquivo_ler_tudo("nao_existe.xyz", 1000, &n) == NULL);
    remove(arq);
    CHECK(!arquivo_existe(arq));

    /* registro: vetor que cresce alem da capacidade inicial e volta do arquivo */
    const char *log = "tmp_teste_registro.log";
    remove(log);
    Registro r;
    registro_iniciar(&r, log);
    for (int i = 0; i < 20; i++) {
        char op[16];
        sprintf(op, "op%d;x\n", i);                    /* ';' e '\n' devem ser neutralizados */
        CHECK(registro_adicionar(&r, op, "foto.bmp", i % 2) == 0);
    }
    CHECK(r.qtd == 20 && r.capacidade >= 20);
    CHECK(strchr(r.itens[3].operacao, ';') == NULL && strchr(r.itens[3].operacao, '\n') == NULL);
    Registro r2;
    registro_iniciar(&r2, NULL);
    CHECK(registro_carregar(&r2, log) == 20 && r2.qtd == 20);
    CHECK(r2.itens[5].sucesso == 1 && r2.itens[4].sucesso == 0);
    CHECK(strcmp(r2.itens[0].arquivo, "foto.bmp") == 0);
    registro_liberar(&r);
    registro_liberar(&r2);
    remove(log);
}

static void teste_stego_senha(void)
{
    printf("[stego com senha e espalhamento]\n");
    cifra_definir_iteracoes(50);                        /* rapido: so para os testes */
    Imagem *img = imagem_aleatoria(80, 60, 7);
    Imagem *orig = clonar_imagem(img);
    const char *texto = "Mensagem secreta: 42 / ola, mundo!";
    Pacote *p = criar_pacote(TIPO_TEXTO, NULL, (const unsigned char *)texto, strlen(texto));
    StatusExtracao st;

    /* cifrado, sequencial */
    CHECK(stego_embutir_ex(img, p, "segredo", 0) == 0);
    CHECK(p->cab.flags == 0);                           /* o pacote original nao e alterado */
    Pacote *r = stego_extrair_ex(img, "segredo", &st);
    CHECK(r != NULL && st == EXTRACAO_OK && strcmp((const char *)r->dados, texto) == 0);
    CHECK(r != NULL && r->cab.flags == FLAG_CIFRADO);
    liberar_pacote(r);
    CHECK(stego_extrair_ex(img, NULL, &st) == NULL && st == EXTRACAO_SENHA_NECESSARIA);
    CHECK(stego_extrair_ex(img, "", &st) == NULL && st == EXTRACAO_SENHA_NECESSARIA);
    CHECK(stego_extrair_ex(img, "errada", &st) == NULL && st == EXTRACAO_CORROMPIDO);
    /* o modo aberto nao enxerga o texto: o que sai e cifra (CRC falha) */
    CHECK(stego_extrair(img, &st) == NULL && st == EXTRACAO_SENHA_NECESSARIA);

    /* o texto nao aparece "em claro" nos bits da imagem */
    Imagem *limpo = clonar_imagem(orig);
    CHECK(stego_embutir_ex(limpo, p, NULL, 0) == 0);
    unsigned char claro_bits[64], cifra_bits[64];
    size_t base = (size_t)TAM_CABECALHO_SERIALIZADO * 8;
    memset(claro_bits, 0, sizeof claro_bits);
    memset(cifra_bits, 0, sizeof cifra_bits);
    for (size_t i = 0; i < strlen(texto) * 8; i++) {
        gravar_bit_msb(claro_bits, i, (unsigned char)(*imagem_canal(limpo, base + i) & 1));
        gravar_bit_msb(cifra_bits, i, (unsigned char)(*imagem_canal(img, base + i) & 1));
    }
    CHECK(memcmp(claro_bits, texto, strlen(texto)) == 0);
    CHECK(memcmp(cifra_bits, texto, strlen(texto)) != 0);
    liberar_imagem(limpo);

    /* dois embutimentos da mesma mensagem e senha geram bits diferentes (sal) */
    Imagem *outra = clonar_imagem(orig);
    CHECK(stego_embutir_ex(outra, p, "segredo", 0) == 0);
    CHECK(imagem_comparar(img, outra, NULL) > 0);
    liberar_imagem(outra);

    /* espalhado */
    Imagem *esp = clonar_imagem(orig);
    CHECK(stego_embutir_ex(esp, p, "segredo", 1) == 0);
    r = stego_extrair_ex(esp, "segredo", &st);
    CHECK(r != NULL && strcmp((const char *)r->dados, texto) == 0);
    CHECK(r != NULL && r->cab.flags == (FLAG_CIFRADO | FLAG_ESPALHADO));
    liberar_pacote(r);
    CHECK(stego_extrair_ex(esp, "Segredo", &st) == NULL && st == EXTRACAO_CORROMPIDO);
    CHECK(stego_extrair_ex(esp, NULL, &st) == NULL && st == EXTRACAO_SENHA_NECESSARIA);
    /* espalhar sem senha nao e permitido e nao toca na imagem */
    Imagem *copia = clonar_imagem(orig);
    CHECK(stego_embutir_ex(copia, p, NULL, 1) == -1);
    CHECK(imagem_comparar(copia, orig, NULL) == 0);
    liberar_imagem(copia);

    /* o espalhamento realmente espalha: as mudancas passam do trecho sequencial */
    size_t ultimo = 0;
    size_t total_canais = imagem_total_canais(esp);
    for (size_t i = 0; i < total_canais; i++)
        if (*imagem_canal(esp, i) != *imagem_canal(orig, i))
            ultimo = i;
    CHECK(ultimo > base + strlen(texto) * 8 + 200);
    liberar_imagem(esp);

    /* arquivo binario com todos os 256 valores de byte */
    unsigned char bin[600];
    for (int i = 0; i < 600; i++)
        bin[i] = (unsigned char)(i * 13 + i / 256);
    Pacote *pb = criar_pacote(TIPO_ARQUIVO, "dados.bin", bin, sizeof bin);
    Imagem *g = imagem_aleatoria(60, 40, 3);
    CHECK(stego_embutir_ex(g, pb, "senha com espaco e acentuacao: \xC3\xA7\xC3\xA3o", 1) == 0);
    r = stego_extrair_ex(g, "senha com espaco e acentuacao: \xC3\xA7\xC3\xA3o", &st);
    CHECK(r != NULL && r->cab.tamanho == 600 && memcmp(r->dados, bin, 600) == 0);
    CHECK(r != NULL && strcmp(r->cab.nome_arquivo, "dados.bin") == 0);
    liberar_pacote(r);

    /* inverter 1 bit em cada canal: so quebra o CRC se o canal guarda um bit do
     * conteudo. O resto (nao usado) continua extraindo normalmente. */
    const char *senha_g = "senha com espaco e acentuacao: \xC3\xA7\xC3\xA3o";
    size_t quebrou = 0, intactos = 0;
    for (size_t i = base; i < imagem_total_canais(g); i++) {
        *imagem_canal(g, i) ^= 1;
        Pacote *t = stego_extrair_ex(g, senha_g, &st);
        if (t == NULL && st == EXTRACAO_CORROMPIDO)
            quebrou++;
        else if (t != NULL)
            intactos++;
        liberar_pacote(t);
        *imagem_canal(g, i) ^= 1;
    }
    CHECK(quebrou == 600 * 8);                           /* exatamente os canais do conteudo */
    CHECK(quebrou + intactos == imagem_total_canais(g) - base);
    liberar_pacote(pb);
    liberar_imagem(g);

    /* capacidade no limite exato, com senha e espalhado */
    Imagem *lim = imagem_aleatoria(64, 48, 11);
    size_t cap = stego_capacidade_payload(lim);
    unsigned char *grande = malloc(cap + 1);
    for (size_t i = 0; i < cap + 1; i++)
        grande[i] = (unsigned char)(i * 31);
    Pacote *cabe = criar_pacote(TIPO_ARQUIVO, NULL, grande, cap);
    Pacote *nao = criar_pacote(TIPO_ARQUIVO, NULL, grande, cap + 1);
    CHECK(stego_embutir_ex(lim, cabe, "k", 1) == 0);
    r = stego_extrair_ex(lim, "k", &st);
    CHECK(r != NULL && r->cab.tamanho == cap && memcmp(r->dados, grande, cap) == 0);
    liberar_pacote(r);
    CHECK(stego_embutir_ex(lim, nao, "k", 1) == -1);
    liberar_pacote(cabe);
    liberar_pacote(nao);
    free(grande);
    liberar_imagem(lim);

    /* flags desconhecidas ou espalhado sem cifra: tratadas como "sem mensagem" */
    Imagem *f = clonar_imagem(orig);
    CHECK(stego_embutir_ex(f, p, "x", 0) == 0);
    Pacote *tmp = criar_pacote(TIPO_TEXTO, NULL, (const unsigned char *)"x", 1);
    tmp->cab.flags = 0x80;
    unsigned char cab[TAM_CABECALHO_SERIALIZADO];
    serializar_cabecalho(&tmp->cab, cab);
    for (size_t i = 0; i < sizeof cab * 8; i++) {
        unsigned char *canal = imagem_canal(f, i);
        *canal = gravar_lsb(*canal, ler_bit_msb(cab, i));
    }
    CHECK(stego_extrair_ex(f, "x", &st) == NULL && st == EXTRACAO_SEM_MENSAGEM);
    tmp->cab.flags = FLAG_ESPALHADO;
    serializar_cabecalho(&tmp->cab, cab);
    for (size_t i = 0; i < sizeof cab * 8; i++) {
        unsigned char *canal = imagem_canal(f, i);
        *canal = gravar_lsb(*canal, ler_bit_msb(cab, i));
    }
    CHECK(stego_extrair_ex(f, "x", &st) == NULL && st == EXTRACAO_SEM_MENSAGEM);
    liberar_pacote(tmp);
    liberar_imagem(f);

    liberar_pacote(p);
    liberar_imagem(orig);
    liberar_imagem(img);
    cifra_definir_iteracoes(0);
}

static void teste_selo(void)
{
    printf("[selo de integridade]\n");
    Imagem *img = imagem_aleatoria(50, 40, 21);
    Imagem *orig = clonar_imagem(img);

    CHECK(selo_verificar(img, NULL) == SELO_AUSENTE);
    CHECK(selo_aplicar(img, NULL) == 0);
    CHECK(selo_verificar(img, NULL) == SELO_VALIDO);
    CHECK(selo_verificar(img, "qualquer") == SELO_VALIDO);   /* SHA: senha e ignorada */

    /* o selo so mexe nos primeiros canais e por 1 nivel */
    int dm = 0;
    size_t alt = imagem_comparar(orig, img, &dm);
    CHECK(alt <= (size_t)(TAM_CABECALHO_SERIALIZADO + 33) * 8 && dm <= 1);

    /* qualquer pixel que mude, em qualquer lugar, e detectado */
    int detectou = 1;
    size_t pontos[] = {0, 1, 500, 983, 984, 985, 3000, 5999};
    for (size_t k = 0; k < sizeof pontos / sizeof *pontos; k++) {
        unsigned char *c = imagem_canal(img, pontos[k]);
        unsigned char antes = *c;
        *c = (unsigned char)(antes ^ 0x80);                 /* muda o bit mais significativo */
        if (selo_verificar(img, NULL) == SELO_VALIDO)
            detectou = 0;
        *c = antes;
    }
    CHECK(detectou);
    CHECK(selo_verificar(img, NULL) == SELO_VALIDO);

    /* mudar so o bit 0 FORA dos canais do selo tambem e detectado */
    unsigned char *fora = imagem_canal(img, 2000);
    *fora ^= 1;
    CHECK(selo_verificar(img, NULL) == SELO_ALTERADO);
    *fora ^= 1;

    /* mudar o bit 0 DENTRO dos canais do proprio selo (cabecalho e impressao)
     * tambem precisa ser detectado: inclui o sal e o nome, que o CRC nao cobre */
    int todos_detectados = 1;
    for (size_t i = 0; i < (size_t)(TAM_CABECALHO_SERIALIZADO + 33) * 8; i++) {
        unsigned char *c = imagem_canal(img, i);
        *c ^= 1;
        if (selo_verificar(img, NULL) == SELO_VALIDO)
            todos_detectados = 0;
        *c ^= 1;
    }
    CHECK(todos_detectados);
    CHECK(selo_verificar(img, NULL) == SELO_VALIDO);

    /* recortar muda as dimensoes: o selo nao pode ser "transplantado" */
    Imagem *outra = imagem_aleatoria(40, 50, 21);          /* mesma quantidade de canais */
    for (size_t i = 0; i < imagem_total_canais(outra); i++)
        *imagem_canal(outra, i) = *imagem_canal(img, i);
    CHECK(selo_verificar(outra, NULL) == SELO_ALTERADO);
    liberar_imagem(outra);

    /* HMAC com senha */
    CHECK(selo_aplicar(img, "chave") == 0);
    CHECK(selo_verificar(img, "chave") == SELO_VALIDO);
    CHECK(selo_verificar(img, NULL) == SELO_SENHA_NECESSARIA);
    CHECK(selo_verificar(img, "outra") == SELO_ALTERADO);

    /* ida e volta por arquivo BMP */
    const char *arq = "tmp_teste_selo.bmp";
    CHECK(salvar_bmp(img, arq) == 0);
    Imagem *lida = carregar_bmp(arq);
    CHECK(lida != NULL && selo_verificar(lida, "chave") == SELO_VALIDO);
    liberar_imagem(lida);
    remove(arq);

    /* imagem pequena demais */
    Imagem *mini = imagem_aleatoria(8, 8, 1);
    CHECK(selo_aplicar(mini, NULL) == -1);
    CHECK(selo_verificar(mini, NULL) == SELO_AUSENTE);
    liberar_imagem(mini);

    /* uma mensagem escondida nao e confundida com selo */
    Pacote *t = criar_pacote(TIPO_TEXTO, NULL, (const unsigned char *)"oi", 2);
    Imagem *m = clonar_imagem(orig);
    CHECK(stego_embutir(m, t) == 0 && selo_verificar(m, NULL) == SELO_AUSENTE);
    liberar_pacote(t);
    liberar_imagem(m);
    liberar_imagem(orig);
    liberar_imagem(img);
}

static void teste_metricas(void)
{
    printf("[metricas]\n");
    Imagem *a = imagem_aleatoria(30, 20, 5);
    Imagem *b = clonar_imagem(a);
    CHECK(metricas_mse(a, b) == 0.0 && metricas_psnr(0.0) < 0);

    *imagem_canal(b, 0) = (unsigned char)(*imagem_canal(b, 0) ^ 1);   /* 1 canal muda 1 nivel */
    double mse = metricas_mse(a, b);
    double esperado = 1.0 / (30.0 * 20.0 * 3.0);
    CHECK(mse > esperado * 0.999999 && mse < esperado * 1.000001);
    double psnr = metricas_psnr(mse);
    CHECK(psnr > 10.0 * 4.0 && psnr < 100.0);
    CHECK(metricas_psnr(1.0) > 48.1 && metricas_psnr(1.0) < 48.2);   /* 10*log10(65025) */

    Imagem *c = imagem_aleatoria(20, 30, 5);
    CHECK(metricas_mse(a, c) == -1.0 && metricas_mapa_diferenca(a, c, 255) == NULL);

    Imagem *mapa = metricas_mapa_diferenca(a, b, 255);
    CHECK(mapa != NULL);
    if (mapa != NULL) {
        CHECK(*imagem_canal(mapa, 0) == 255 && *imagem_canal(mapa, 1) == 0);
        liberar_imagem(mapa);
    }
    Imagem *suave = metricas_mapa_diferenca(a, b, 10);
    CHECK(suave != NULL && *imagem_canal(suave, 0) == 10);
    liberar_imagem(suave);

    Imagem *plano = metricas_plano_de_bits(a, 0);
    CHECK(plano != NULL && metricas_plano_de_bits(a, 8) == NULL);
    int ok = plano != NULL;
    for (size_t i = 0; ok && i < imagem_total_canais(a); i++)
        ok = *imagem_canal(plano, i) == ((*imagem_canal(a, i) & 1) ? 255 : 0);
    CHECK(ok);
    liberar_imagem(plano);
    liberar_imagem(a);
    liberar_imagem(b);
    liberar_imagem(c);
}

static void teste_rastreio(void)
{
    printf("[rastreador de vazamentos]\n");
    cifra_definir_iteracoes(50);
    const char *csv = "tmp_teste_dest.csv";
    const char *texto = "nome;email\n"
                        "\xEF\xBB\xBF" "ignorado?;x\n"      /* BOM no meio nao e tratado: vira nome */
                        "Henry Gabriel;henry@exemplo.com\r\n"
                        "\n"
                        "  Jo\xC3\xA3o ../Silva , joao@exemplo.com \n"
                        "SemEmail\n"
                        "Henry Gabriel;henry2@exemplo.com";       /* nome repetido, sem \\n final */
    CHECK(escrever_arquivo(csv, (const unsigned char *)texto, strlen(texto)));
    int qtd = 0;
    Destinatario *lista = rastreio_carregar_csv(csv, &qtd);
    CHECK(lista != NULL && qtd == 5);
    if (lista == NULL) {
        remove(csv);
        return;
    }
    CHECK(strcmp(lista[1].nome, "Henry Gabriel") == 0 && strcmp(lista[1].email, "henry@exemplo.com") == 0);
    CHECK(strcmp(lista[2].email, "joao@exemplo.com") == 0);
    CHECK(lista[3].email[0] == '\0' && strcmp(lista[3].nome, "SemEmail") == 0);
    CHECK(rastreio_carregar_csv("nao_existe.csv", &qtd) == NULL);

    /* BOM no inicio do arquivo */
    const char *bom = "\xEF\xBB\xBF" "Zeca;z@e.com\n";
    CHECK(escrever_arquivo(csv, (const unsigned char *)bom, strlen(bom)));
    int q2 = 0;
    Destinatario *l2 = rastreio_carregar_csv(csv, &q2);
    CHECK(l2 != NULL && q2 == 1 && strcmp(l2[0].nome, "Zeca") == 0);
    free(l2);
    remove(csv);

    Imagem *orig = imagem_aleatoria(100, 70, 33);
    const char *pasta = "tmp_teste_copias";
    const char *lote = "tmp_teste_lote.csv";
    int geradas = rastreio_gerar(orig, "foto.bmp", lista, qtd, pasta, NULL, 0, lote);
    CHECK(geradas == qtd);

    /* IDs unicos, formato correto, arquivos distintos */
    int unicos = 1;
    for (int i = 0; i < qtd; i++) {
        if (strlen(lista[i].id) != TAM_ID_COPIA || strncmp(lista[i].id, "GF-", 3) != 0)
            unicos = 0;
        for (int j = 0; j < i; j++)
            if (strcmp(lista[i].id, lista[j].id) == 0 || strcmp(lista[i].arquivo, lista[j].arquivo) == 0)
                unicos = 0;
    }
    CHECK(unicos);
    CHECK(strstr(lista[2].arquivo, "..") == NULL);          /* nome do destinatario foi sanitizado */

    /* cada copia identifica o seu dono e e quase igual ao original */
    int todos = 1, perto = 1;
    for (int i = 0; i < qtd; i++) {
        Imagem *copia = carregar_bmp(lista[i].arquivo);
        char id[TAM_ID_COPIA + 1];
        Destinatario dono;
        if (copia == NULL) {
            todos = perto = 0;
            continue;
        }
        StatusRastreio st = rastreio_identificar(copia, NULL, lote, id, &dono);
        if (st != RASTREIO_OK || strcmp(id, lista[i].id) != 0 || strcmp(dono.nome, lista[i].nome) != 0 ||
            strcmp(dono.email, lista[i].email) != 0)
            todos = 0;
        int dm = 0;
        imagem_comparar(orig, copia, &dm);
        if (dm > 1)
            perto = 0;
        liberar_imagem(copia);
        remove(lista[i].arquivo);
    }
    CHECK(todos && perto);

    /* ID fora do livro-razao, original sem ID */
    char id[TAM_ID_COPIA + 1];
    Destinatario dono;
    CHECK(rastreio_identificar(orig, NULL, lote, id, &dono) == RASTREIO_SEM_ID);
    Pacote *p = criar_pacote(TIPO_RASTREIO, NULL, (const unsigned char *)"GF-000000000000", TAM_ID_COPIA);
    Imagem *desc = clonar_imagem(orig);
    CHECK(stego_embutir(desc, p) == 0);
    CHECK(rastreio_identificar(desc, NULL, lote, id, &dono) == RASTREIO_ID_DESCONHECIDO);
    CHECK(strcmp(id, "GF-000000000000") == 0);
    liberar_pacote(p);
    liberar_imagem(desc);

    /* com senha (cifrado + espalhado) */
    geradas = rastreio_gerar(orig, "foto.bmp", lista, qtd, pasta, "lote-2026", 1, lote);
    CHECK(geradas == qtd);
    Imagem *copia = carregar_bmp(lista[1].arquivo);
    CHECK(copia != NULL);
    if (copia != NULL) {
        CHECK(rastreio_identificar(copia, "lote-2026", lote, id, &dono) == RASTREIO_OK);
        CHECK(strcmp(dono.nome, "Henry Gabriel") == 0 && strcmp(id, lista[1].id) == 0);
        CHECK(rastreio_identificar(copia, NULL, lote, id, &dono) == RASTREIO_SENHA);
        CHECK(rastreio_identificar(copia, "errada", lote, id, &dono) == RASTREIO_SENHA);
        liberar_imagem(copia);
    }
    for (int i = 0; i < qtd; i++)
        remove(lista[i].arquivo);
    remove(lote);
    CHECK(arquivo_remover(pasta) == 0);          /* pasta ja vazia */
    free(lista);
    liberar_imagem(orig);
    cifra_definir_iteracoes(0);
}

/* Erros achados na revisao: cada teste abaixo falhava antes da correcao. */
static void teste_regressoes(void)
{
    printf("[regressoes]\n");
    cifra_definir_iteracoes(100);

    /* 1) um segundo lote de copias nao pode apagar o livro-razao do primeiro */
    const char *csv = "tmp_reg.csv", *pasta = "tmp_reg_copias", *lote = "tmp_reg_lote.csv";
    const char *texto = "Henry;a@e.com\nBia;b@e.com\n";
    CHECK(escrever_arquivo(csv, (const unsigned char *)texto, strlen(texto)));
    int q = 0;
    Destinatario *l = rastreio_carregar_csv(csv, &q);
    CHECK(l != NULL && q == 2);
    if (l != NULL && q == 2) {
        Imagem *orig = imagem_aleatoria(60, 40, 5);
        CHECK(rastreio_gerar(orig, "foto.bmp", l, q, pasta, NULL, 0, lote) == 2);
        char id1[TAM_ID_COPIA + 1], arq1[TAM_ARQ_DEST];
        snprintf(id1, sizeof id1, "%s", l[0].id);
        snprintf(arq1, sizeof arq1, "%s", l[0].arquivo);

        CHECK(rastreio_gerar(orig, "foto.bmp", l, q, pasta, NULL, 0, lote) == 2);
        CHECK(strcmp(arq1, l[0].arquivo) != 0);          /* a copia antiga nao foi sobrescrita */
        Imagem *antiga = carregar_bmp(arq1);
        char id[TAM_ID_COPIA + 1];
        Destinatario dono;
        CHECK(antiga != NULL && rastreio_identificar(antiga, NULL, lote, id, &dono) == RASTREIO_OK);
        CHECK(strcmp(id, id1) == 0 && strcmp(dono.nome, "Henry") == 0);
        liberar_imagem(antiga);
        remove(arq1);
        remove(l[1].arquivo);
        for (int i = 0; i < q; i++)
            remove(l[i].arquivo);
        arquivo_remover("tmp_reg_copias/foto_002_Bia.bmp");
        liberar_imagem(orig);
    }
    free(l);
    remove(lote);
    arquivo_remover(pasta);

    /* 2) um arquivo binario escolhido como CSV nao vira lista de destinatarios */
    const unsigned char binario[] = { 'B', 'M', 0, 0, 1, 2, 3, '\n', 7, 8 };
    CHECK(escrever_arquivo(csv, binario, sizeof binario));
    int qb = 0;
    Destinatario *lb = rastreio_carregar_csv(csv, &qb);
    CHECK(lb == NULL);
    free(lb);

    /* 3) CSV salvo pelo Excel em Windows-1252: os acentos viram UTF-8 */
    const char *ansi = "Jo\xE3o Concei\xE7\xE3o;j@e.com\n";
    CHECK(escrever_arquivo(csv, (const unsigned char *)ansi, strlen(ansi)));
    int qa = 0;
    Destinatario *la = rastreio_carregar_csv(csv, &qa);
    CHECK(la != NULL && qa == 1 && strcmp(la[0].nome, "Jo\xC3\xA3o Concei\xC3\xA7\xC3\xA3o") == 0);
    free(la);
    remove(csv);

    /* 4) o mesmo arquivo escrito de formas diferentes e reconhecido */
    const char *a1 = "tmp_reg_igual.bin";
    CHECK(escrever_arquivo(a1, binario, sizeof binario));
    char atual[1024], absoluto[1100];
    arquivo_pasta_atual(atual, sizeof atual);
    snprintf(absoluto, sizeof absoluto, "%s/%s", atual, a1);
    CHECK(arquivo_mesmo(a1, absoluto));
    CHECK(arquivo_mesmo("./tmp_reg_igual.bin", a1));
    CHECK(!arquivo_mesmo(a1, "tmp_reg_outro.bin"));
#ifdef _WIN32
    CHECK(arquivo_mesmo("TMP_REG_IGUAL.BIN", a1));       /* o Windows ignora maiusculas */
#endif
    remove(a1);

    /* 5) nunca sobrescrever um arquivo recuperado, mesmo depois de 100 iguais */
    arquivo_criar_pasta("tmp_reg_livre");
    char destino[128];
    int repetiu = 0;
    for (int i = 0; i < 105; i++) {
        arquivo_caminho_livre("tmp_reg_livre", "x.txt", destino, sizeof destino);
        if (arquivo_existe(destino))
            repetiu = 1;
        CHECK(escrever_arquivo(destino, binario, 1));
    }
    CHECK(!repetiu);
    remove("tmp_reg_livre/x.txt");
    for (int i = 1; i < 105; i++) {
        snprintf(destino, sizeof destino, "tmp_reg_livre/%d_x.txt", i);
        remove(destino);
    }
    arquivo_remover("tmp_reg_livre");
    cifra_definir_iteracoes(0);
}

/* ---------- modo auxiliar: CRC dos pixels ------------------------------ */

static int modo_hash(const char *caminho)
{
    Imagem *img = carregar_bmp(caminho);
    if (img == NULL)
        return 1;
    size_t n = imagem_total_canais(img);
    unsigned char *rgb = malloc(n);
    if (rgb == NULL) {
        liberar_imagem(img);
        return 1;
    }
    for (size_t i = 0; i < n; i++)
        rgb[i] = *imagem_canal(img, i);
    printf("%d %d %08X\n", img->largura, img->altura, (unsigned)crc32_calcular(rgb, n));
    free(rgb);
    liberar_imagem(img);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--hash") == 0)
        return modo_hash(argv[2]);

    setvbuf(stdout, NULL, _IONBF, 0);   /* mensagens de erro e de teste na ordem certa */

    teste_bits();
    teste_crc();
    teste_imagem_memoria();
    teste_bmp_ida_e_volta();
    teste_bmp_ordem_das_linhas();
    teste_bmp_entradas_invalidas();
    teste_pacote();
    teste_stego();
    teste_stego_via_arquivo();
    teste_sha256();
    teste_chacha();
    teste_aleatorio_e_arquivo();
    teste_caminho_longo();
    teste_stego_senha();
    teste_selo();
    teste_metricas();
    teste_rastreio();
    teste_regressoes();

    printf("\n%d verificacoes, %d falha(s).\n", total, falhas);
    return falhas == 0 ? 0 : 1;
}
