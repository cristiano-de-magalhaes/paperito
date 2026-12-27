![Paperito: leitor de livros e crachá digital para o M5Stack PaperS3](images/cover.png)

# Paperito 0.4.0

Por Cristiano de Magalhães, github.com/cristiano-de-magalhaes

Leitor de livros e crachá digital para o M5Stack PaperS3, compatível com o M5Launcher.

**Estado:** a versão 0.4.0, que desliga com a capa do livro na tela, funcionou em um PaperS3 real.

## Telas

![Leitura, menu, marcadores e crachá](images/screens.png)

## Idiomas

O app começa em inglês. Em **utilities**, toque em **Language** e escolha: English, Português do Brasil, Español, Italiano, Deutsch, 日本語, 简体中文, 한국어 ou Русский. A escolha fica guardada. Os textos estão em `lib/core/i18n.cpp`, e `python3 test/check_i18n.py` acusa qualquer texto sem tradução.

![Menu do app nos nove idiomas e lista de idiomas](images/languages.png)

## Instalar

**Pelo M5Launcher:** copie `Paperito-PaperS3.bin` para o cartão SD, abra o Launcher, escolha o arquivo no SD e mande instalar. O Launcher precisa ter cerca de 8,5 MB livres na memória do aparelho (6,5 MB do app e 2 MB de memória interna para livros).

**Direto pelo USB (apaga o Launcher e o que estiver instalado):**

    esptool --chip esp32s3 write-flash 0x0 Paperito-PaperS3.bin

Reinstalar pode apagar os arquivos da memória interna. Os do cartão SD, incluindo preferências, marcadores e progresso, não são afetados.

## Usar

| Gesto | O que faz |
|---|---|
| Toque à direita / esquerda (ou deslizar) | Próxima página / página anterior |
| Tocar e segurar | Menu: abrir livro, sumário, ir para, fonte, tamanho, entrelinhas e outros |
| Toque em um link do livro | Mostra o endereço completo e pergunta se quer seguir |
| Canto superior direito | Adicionar ou remover um marcador |
| Canto superior esquerdo | Lista de marcadores |
| Segurar um arquivo na lista | Abrir, copiar entre o SD e a memória interna, excluir |

No e-badge, tocar e segurar abre a escolha da imagem ou do PDF, o ajuste, a rotação e a tela cheia. Com a tela cheia, um toque mostra as abas de novo.

## Preferências

Ficam em arquivos TOML na pasta `paperito_cnfg` do cartão SD:

| Arquivo | Conteúdo |
|---|---|
| `settings.toml` | Idioma, fonte, tamanho, margem, espaçamentos e crachá. Pode ser editado no computador |
| `state.toml` | Livro aberto, recentes e estatísticas do dia |
| `books/*.toml` | Posição e marcadores de cada livro |

O aparelho regrava os arquivos, então comentários acrescentados à mão se perdem. Uma cópia de `settings.toml` e `state.toml` fica na memória interna, para quando o cartão estiver fora.

## Links

Os links aparecem sublinhados. Os que levam a outro ponto do livro mostram a página de destino, e depois a linha de estatísticas vira **Voltar à página**. Os de internet abrem um QR code para o celular, porque o app não tem navegador.

![Confirmação de links, volta à página e QR code](images/links.png)

## Desligar com a capa

Em **utilities**, **Desligar com a capa do livro** deixa na tela a capa do livro aberto e, no rodapé, as estatísticas de leitura. Em PDF, usa a primeira página. Um livro sem capa recebe uma simples, com título e autor. Ligado ao USB, o aparelho não desliga de fato: a capa fica até o próximo toque.

![Botão, capa com estatísticas e capa simples](images/power-off-cover.png)

## Formatos

- Livros: EPUB, MOBI, AZW, AZW3, PRC, PDF, TXT, MD, HTML, FB2.
- Crachá: PNG, JPG, BMP, GIF (primeiro quadro, até 1,4 megapixel) e a primeira página de um PDF.
- Fontes incluídas: Literata, Bitter e Atkinson Hyperlegible, com Noto Sans e Droid Sans Fallback para russo, chinês, japonês e coreano. Outras fontes TTF ou OTF podem ir na pasta `/fonts` do cartão (ainda não testado).

## Limites

- Livros com DRM (a maioria das compras no Kindle) e no formato KFX não abrem.
- TXT e HTML de até 3 MB. Livros maiores funcionam em EPUB, MOBI ou AZW3.
- Chinês, japonês e coreano têm os cerca de 7.700 caracteres mais comuns. Os raros e o árabe ficam de fora, a menos que haja uma fonte com eles na pasta `/fonts` do cartão. Japonês e chinês dividem o mesmo desenho de letra, por isso alguns kanji aparecem na forma chinesa.
- Links dentro de MOBI e AZW3 foram implementados, mas não havia um arquivo para testar.
- MOBI com a compressão HUFF/CDIC foi implementado, mas não havia um arquivo para testar.

## Convivência com o M5Launcher

- Usa somente a própria partição (`paperito`), encontrada pelo nome.
- Guarda ajustes, marcadores e estatísticas em arquivos do cartão SD, sem tocar na NVS que os firmwares compartilham.
- Não altera a partição de inicialização. O botão Reiniciar, na aba utilities, devolve o controle ao Launcher.

## Compilar

    pio run                                  # gera dist/Paperito-PaperS3.bin
    python3 test/check_bin.py dist/Paperito-PaperS3.bin
    bash scripts/build_sim.sh                # simulador: test/build/sim <pasta com sd/ e int/> <saída> < test/shots.txt

## Licença

AGPL-3.0, porque inclui o MuPDF (Artifex). Quem distribuir o binário deve oferecer também o código. As fontes usam a licença OFL, exceto a Droid Sans Fallback, que usa a Apache 2.0. O gerador de QR code (`lib/core/qrcode.c`) é de Richard Moore, com licença MIT.
