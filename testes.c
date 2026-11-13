/* Testes automaticos da semana 1.
 *   make teste              -> roda todos os testes
 *   ./testes --hash a.bmp   -> imprime dimensoes e CRC-32 dos pixels RGB
 *                              (usado para comparar com outra ferramenta) */
#include "bits.h"
#include "checksum.h"
#include "imagem.h"
#include "pacote.h"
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

    memset(p->cab.nonce, 0xAB, TAM_NONCE);
    unsigned char bytes[TAM_CABECALHO_SERIALIZADO];
    serializar_cabecalho(&p->cab, bytes);
    CHECK(bytes[0] == 'G' && bytes[1] == 'F' && bytes[2] == 'R' && bytes[3] == '1');

    Cabecalho lido;
    CHECK(desserializar_cabecalho(bytes, &lido) == 1);
    CHECK(lido.tipo == TIPO_TEXTO && lido.tamanho == 3 && lido.crc == p->cab.crc);
    CHECK(strcmp(lido.nome_arquivo, "nota.txt") == 0);
    CHECK(lido.nonce[0] == 0xAB && lido.nonce[TAM_NONCE - 1] == 0xAB);

    bytes[0] = 'X';                               /* assinatura errada */
    CHECK(desserializar_cabecalho(bytes, &lido) == 0);

    memset(bytes + 26, 'A', TAM_NOME_ARQUIVO);    /* nome sem terminador vindo de fora */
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

    printf("\n%d verificacoes, %d falha(s).\n", total, falhas);
    return falhas == 0 ? 0 : 1;
}
