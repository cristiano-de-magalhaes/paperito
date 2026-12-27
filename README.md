![Paperito: leitor de livros e crachá digital para o M5Stack PaperS3](images/cover.png)

# Paperito 0.2.0

Por Cristiano de Magalhães, github.com/cristiano-de-magalhaes

Leitor de livros e crachá digital para o M5Stack PaperS3, compatível com o M5Launcher.

**Estado:** a versão 0.1.2 funcionou em um PaperS3 real. A 0.2.0, com nove idiomas, foi conferida em um simulador e no emulador do ESP32-S3, ainda não no aparelho.

## Telas

![Leitura, menu, marcadores e crachá](images/screens.png)

## Idiomas

O app começa em inglês. Em **utilities**, toque em **Language** e escolha: English, Português do Brasil, Español, Italiano, Deutsch, 日本語, 简体中文, 한국어 ou Русский. A escolha fica guardada. Os textos estão em `lib/core/i18n.cpp`, e `python3 test/check_i18n.py` acusa qualquer texto sem tradução.

![Menu do app nos nove idiomas e lista de idiomas](images/languages.png)

## Instalar

**Pelo M5Launcher:** copie `Paperito-PaperS3.bin` para o cartão SD, abra o Launcher, escolha o arquivo no SD e mande instalar. O Launcher precisa ter cerca de 8,5 MB livres na memória do aparelho (6,5 MB do app e 2 MB de memória interna para livros).

**Direto pelo USB (apaga o Launcher e o que estiver instalado):**

    esptool --chip esp32s3 write-flash 0x0 Paperito-PaperS3.bin

Reinstalar pode apagar os arquivos da memória interna. Os do cartão SD não são afetados.

## Usar

| Gesto | O que faz |
|---|---|
| Toque à direita / esquerda (ou deslizar) | Próxima página / página anterior |
| Tocar e segurar | Menu: abrir livro, sumário, ir para, fonte, tamanho, entrelinhas e outros |
| Canto superior direito | Adicionar ou remover um marcador |
| Canto superior esquerdo | Lista de marcadores |
| Segurar um arquivo na lista | Abrir, copiar entre o SD e a memória interna, excluir |

No e-badge, tocar e segurar abre a escolha da imagem ou do PDF, o ajuste, a rotação e a tela cheia. Com a tela cheia, um toque mostra as abas de novo.

## Formatos

- Livros: EPUB, MOBI, AZW, AZW3, PRC, PDF, TXT, MD, HTML, FB2.
- Crachá: PNG, JPG, BMP, GIF (primeiro quadro, até 1,4 megapixel) e a primeira página de um PDF.
- Fontes incluídas: Literata, Bitter e Atkinson Hyperlegible, com Noto Sans e Droid Sans Fallback para russo, chinês, japonês e coreano. Outras fontes TTF ou OTF podem ir na pasta `/fonts` do cartão (ainda não testado).

## Limites

- Livros com DRM (a maioria das compras no Kindle) e no formato KFX não abrem.
- TXT e HTML de até 3 MB. Livros maiores funcionam em EPUB, MOBI ou AZW3.
- Chinês, japonês e coreano têm os cerca de 7.700 caracteres mais comuns. Os raros e o árabe ficam de fora, a menos que haja uma fonte com eles na pasta `/fonts` do cartão. Japonês e chinês dividem o mesmo desenho de letra, por isso alguns kanji aparecem na forma chinesa.
- MOBI com a compressão HUFF/CDIC foi implementado, mas não havia um arquivo para testar.

## Convivência com o M5Launcher

- Usa somente a própria partição (`paperito`), encontrada pelo nome.
- Guarda ajustes, marcadores e estatísticas em arquivos, sem tocar na NVS que os firmwares compartilham.
- Não altera a partição de inicialização. O botão Reiniciar, na aba utilities, devolve o controle ao Launcher.

## Compilar

    pio run                                  # gera dist/Paperito-PaperS3.bin
    python3 test/check_bin.py dist/Paperito-PaperS3.bin
    bash scripts/build_sim.sh                # simulador: test/build/sim <pasta com sd/ e int/> <saída> < test/shots.txt

## Licença

AGPL-3.0, porque inclui o MuPDF (Artifex). Quem distribuir o binário deve oferecer também o código. As fontes usam a licença OFL, exceto a Droid Sans Fallback, que usa a Apache 2.0.
