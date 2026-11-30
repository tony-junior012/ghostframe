#ifndef INTRO_H
#define INTRO_H

/* Abertura animada: a historia de uma foto que vazou e de como o programa descobre quem foi
 * (cerca de 30 s; qualquer tecla pula). Nada nela e "efeito de mentira": a foto
 * demonstrativa e gerada na hora, a mensagem e escondida com a senha e
 * espalhada pelos mesmos modulos do programa (stego_embutir_ex), os pontos do
 * "raio-X" sao os pixels que realmente mudaram e o texto no final e o que
 * stego_extrair_ex le de volta. Qualquer tecla ou clique pula. */
void intro_executar(void);

#endif /* INTRO_H */
