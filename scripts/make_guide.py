#!/usr/bin/env python3
"""Writes the guide in each interface language to data/, the only files in a fresh internal memory."""
import os, zipfile
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
GUIDES = [   # language, file, title, contents, chapters
("pt-BR", "Português do Brasil", "Guia do Paperito", "Sumário", [
 ("Bem-vindo", """<p>Este é o Paperito, um leitor de livros e crachá digital para o M5Stack PaperS3.</p>
<p>As três abas ficam no rodapé: <b>e-reader</b>, <b>e-badge</b> e <b>utilities</b>. Toque em uma delas para trocar. O idioma é escolhido em <b>utilities</b>.</p>
<p>Toque no lado direito desta página para continuar.</p>"""),
 ("Como ler", """<ul><li><b>Lado direito:</b> próxima página.</li><li><b>Lado esquerdo:</b> página anterior.</li>
<li><b>Tocar e segurar</b> em qualquer lugar: abre o menu, com a escolha do livro, fonte, tamanho e entrelinhas.</li>
<li><b>Canto superior direito:</b> coloca ou remove um marcador.</li>
<li><b>Canto superior esquerdo:</b> lista de marcadores.</li></ul>
<p>As estatísticas de leitura ficam logo acima das abas.</p>"""),
 ("Seus arquivos", """<p>Copie os livros para o cartão SD, em qualquer pasta. Toque e segure, escolha <b>Abrir livro</b> e navegue pelas pastas do cartão ou da memória interna.</p>
<p>Formatos: EPUB, MOBI, AZW, AZW3, PDF, TXT, HTML e FB2.</p>
<p>Livros com proteção (DRM) e no formato KFX, comuns nas compras recentes da Amazon, não abrem.</p>
<p>Em PDF, o menu oferece três modos: a página inteira, a página sem as margens e somente o texto, com a fonte que você escolher.</p>"""),
 ("Seu crachá", """<p>Na aba <b>e-badge</b>, toque e segure para escolher uma imagem ou um PDF. A imagem continua ali na próxima vez que você ligar o aparelho.</p>
<p>O tamanho ideal é 540 × 960 pontos com a opção <b>Tela cheia</b>.</p>
<p>A opção <b>Desligar e manter o crachá na tela</b> não gasta bateria: o papel eletrônico conserva a imagem.</p>"""),
]),
("en", "English", "Paperito Guide", "Contents", [
 ("Welcome", """<p>This is Paperito, a book reader and digital badge for the M5Stack PaperS3.</p>
<p>The three tabs are at the bottom: <b>e-reader</b>, <b>e-badge</b> and <b>utilities</b>. Tap one to switch. The language is set in <b>utilities</b>.</p>
<p>Tap the right side of this page to continue.</p>"""),
 ("How to read", """<ul><li><b>Right side:</b> next page.</li><li><b>Left side:</b> previous page.</li>
<li><b>Touch and hold</b> anywhere: opens the menu, where you choose the book, font, size and line spacing.</li>
<li><b>Top right corner:</b> adds or removes a bookmark.</li>
<li><b>Top left corner:</b> list of bookmarks.</li></ul>
<p>Reading statistics are just above the tabs.</p>"""),
 ("Your files", """<p>Copy books to the SD card, in any folder. Touch and hold, choose <b>Open book</b> and browse the folders of the card or the internal memory.</p>
<p>Formats: EPUB, MOBI, AZW, AZW3, PDF, TXT, HTML and FB2.</p>
<p>Books with DRM protection and books in KFX format, common in recent Amazon purchases, do not open.</p>
<p>For PDFs, the menu offers three modes: the whole page, the page without its margins, and only the text, in the font you choose.</p>"""),
 ("Your badge", """<p>In the <b>e-badge</b> tab, touch and hold to choose an image or a PDF. The image is still there the next time you turn the device on.</p>
<p>The ideal size is 540 × 960 pixels with the <b>Full screen</b> option.</p>
<p>The <b>Turn off and keep the badge</b> option uses no battery: electronic paper holds the image.</p>"""),
]),
("es", "Español", "Guía de Paperito", "Índice", [
 ("Bienvenida", """<p>Este es Paperito, un lector de libros y credencial digital para el M5Stack PaperS3.</p>
<p>Las tres pestañas están abajo: <b>e-reader</b>, <b>e-badge</b> y <b>utilities</b>. Toca una para cambiar. El idioma se elige en <b>utilities</b>.</p>
<p>Toca el lado derecho de esta página para continuar.</p>"""),
 ("Cómo leer", """<ul><li><b>Lado derecho:</b> página siguiente.</li><li><b>Lado izquierdo:</b> página anterior.</li>
<li><b>Mantener pulsado</b> en cualquier lugar: abre el menú, donde eliges el libro, la fuente, el tamaño y el interlineado.</li>
<li><b>Esquina superior derecha:</b> añade o quita un marcador.</li>
<li><b>Esquina superior izquierda:</b> lista de marcadores.</li></ul>
<p>Las estadísticas de lectura están justo encima de las pestañas.</p>"""),
 ("Tus archivos", """<p>Copia los libros a la tarjeta SD, en cualquier carpeta. Mantén pulsado, elige <b>Abrir libro</b> y recorre las carpetas de la tarjeta o de la memoria interna.</p>
<p>Formatos: EPUB, MOBI, AZW, AZW3, PDF, TXT, HTML y FB2.</p>
<p>Los libros con protección (DRM) y en formato KFX, comunes en las compras recientes de Amazon, no se abren.</p>
<p>En PDF, el menú ofrece tres modos: la página completa, la página sin los márgenes y solo el texto, con la fuente que elijas.</p>"""),
 ("Tu credencial", """<p>En la pestaña <b>e-badge</b>, mantén pulsado para elegir una imagen o un PDF. La imagen seguirá ahí la próxima vez que enciendas el dispositivo.</p>
<p>El tamaño ideal es 540 × 960 puntos con la opción <b>Pantalla completa</b>.</p>
<p>La opción <b>Apagar y dejar la credencial</b> no gasta batería: el papel electrónico conserva la imagen.</p>"""),
]),
("it", "Italiano", "Guida di Paperito", "Indice", [
 ("Benvenuto", """<p>Questo è Paperito, un lettore di libri e badge digitale per M5Stack PaperS3.</p>
<p>Le tre schede sono in basso: <b>e-reader</b>, <b>e-badge</b> e <b>utilities</b>. Toccane una per cambiare. La lingua si sceglie in <b>utilities</b>.</p>
<p>Tocca il lato destro di questa pagina per continuare.</p>"""),
 ("Come leggere", """<ul><li><b>Lato destro:</b> pagina successiva.</li><li><b>Lato sinistro:</b> pagina precedente.</li>
<li><b>Tenere premuto</b> in qualsiasi punto: apre il menu, dove scegli libro, carattere, dimensione e interlinea.</li>
<li><b>Angolo in alto a destra:</b> aggiunge o rimuove un segnalibro.</li>
<li><b>Angolo in alto a sinistra:</b> elenco dei segnalibri.</li></ul>
<p>Le statistiche di lettura sono subito sopra le schede.</p>"""),
 ("I tuoi file", """<p>Copia i libri nella scheda SD, in qualsiasi cartella. Tieni premuto, scegli <b>Apri libro</b> e sfoglia le cartelle della scheda o della memoria interna.</p>
<p>Formati: EPUB, MOBI, AZW, AZW3, PDF, TXT, HTML e FB2.</p>
<p>I libri con protezione DRM e quelli in formato KFX, comuni negli acquisti recenti su Amazon, non si aprono.</p>
<p>Per i PDF il menu offre tre modalità: la pagina intera, la pagina senza margini e solo il testo, con il carattere che preferisci.</p>"""),
 ("Il tuo badge", """<p>Nella scheda <b>e-badge</b>, tieni premuto per scegliere un'immagine o un PDF. L'immagine sarà ancora lì alla prossima accensione.</p>
<p>La dimensione ideale è 540 × 960 pixel con l'opzione <b>Schermo intero</b>.</p>
<p>L'opzione <b>Spegni e lascia il badge</b> non consuma batteria: la carta elettronica conserva l'immagine.</p>"""),
]),
("de", "Deutsch", "Paperito-Anleitung", "Inhalt", [
 ("Willkommen", """<p>Das ist Paperito, ein Buchleser und digitaler Badge für den M5Stack PaperS3.</p>
<p>Die drei Reiter sind unten: <b>e-reader</b>, <b>e-badge</b> und <b>utilities</b>. Tippe auf einen, um zu wechseln. Die Sprache wählst du in <b>utilities</b>.</p>
<p>Tippe auf die rechte Seite dieser Seite, um fortzufahren.</p>"""),
 ("So liest du", """<ul><li><b>Rechte Seite:</b> nächste Seite.</li><li><b>Linke Seite:</b> vorherige Seite.</li>
<li><b>Tippen und halten,</b> egal wo: öffnet das Menü mit Buch, Schrift, Größe und Zeilenabstand.</li>
<li><b>Ecke oben rechts:</b> setzt oder entfernt ein Lesezeichen.</li>
<li><b>Ecke oben links:</b> Liste der Lesezeichen.</li></ul>
<p>Die Lesestatistik steht direkt über den Reitern.</p>"""),
 ("Deine Dateien", """<p>Kopiere die Bücher auf die SD-Karte, in einen beliebigen Ordner. Tippe und halte, wähle <b>Buch öffnen</b> und blättere durch die Ordner der Karte oder des internen Speichers.</p>
<p>Formate: EPUB, MOBI, AZW, AZW3, PDF, TXT, HTML und FB2.</p>
<p>Bücher mit DRM-Schutz und im KFX-Format, das bei neueren Amazon-Käufen üblich ist, lassen sich nicht öffnen.</p>
<p>Für PDFs bietet das Menü drei Modi: die ganze Seite, die Seite ohne Ränder und nur den Text in der gewählten Schrift.</p>"""),
 ("Dein Badge", """<p>Tippe und halte im Reiter <b>e-badge</b>, um ein Bild oder PDF zu wählen. Das Bild ist beim nächsten Einschalten noch da.</p>
<p>Ideal sind 540 × 960 Pixel mit der Option <b>Vollbild</b>.</p>
<p>Die Option <b>Ausschalten, Badge bleibt sichtbar</b> braucht keinen Strom: Elektronisches Papier behält das Bild.</p>"""),
]),
("ja", "日本語", "Paperito ガイド", "目次", [
 ("ようこそ", """<p>PaperitoはM5Stack PaperS3用の電子書籍リーダー兼デジタルバッジです。</p>
<p>画面の下に<b>e-reader</b>, <b>e-badge</b>、<b>utilities</b>の3つのタブがあります。タップすると切り替わります。言語は<b>utilities</b>で選べます。</p>
<p>続けるには、このページの右側をタップしてください。</p>"""),
 ("読み方", """<ul><li><b>右側：</b> 次のページ。</li><li><b>左側：</b> 前のページ。</li>
<li><b>長押し：</b> 画面のどこでもメニューが開き、本、フォント、文字サイズ、行間を選べます。</li>
<li><b>右上の角：</b> しおりを追加、または外します。</li>
<li><b>左上の角：</b> しおりの一覧。</li></ul>
<p>読書の統計はタブのすぐ上に表示されます。</p>"""),
 ("ファイル", """<p>本をSDカードの好きなフォルダーにコピーします。長押しして<b>本を開く</b>を選び、カードまたは内部メモリのフォルダーから選びます。</p>
<p>対応形式：EPUB、MOBI、AZW、AZW3、PDF、TXT、HTML、FB2。</p>
<p>DRMで保護された本と、最近のAmazonの本に多いKFX形式は開けません。</p>
<p>PDFにはメニューに3つのモードがあります。ページ全体、余白なし、好きなフォントでの文字のみです。</p>"""),
 ("バッジ", """<p><b>e-badge</b>タブで長押しし、画像またはPDFを選びます。次に電源を入れたときも画像は残っています。</p>
<p>最適なサイズは540 × 960ピクセルで、<b>全画面</b>をオンにします。</p>
<p><b>バッジを表示したまま電源オフ</b>は電池を使いません。電子ペーパーが画像を保ちます。</p>"""),
]),
("zh-CN", "简体中文", "Paperito 指南", "目录", [
 ("欢迎", """<p>Paperito 是适用于 M5Stack PaperS3 的电子书阅读器和数字胸牌。</p>
<p>屏幕底部有三个标签：<b>e-reader</b>, <b>e-badge</b> 和 <b>utilities</b>。点按即可切换。语言在 <b>utilities</b> 中选择。</p>
<p>点按本页右侧继续。</p>"""),
 ("如何阅读", """<ul><li><b>右侧：</b> 下一页。</li><li><b>左侧：</b> 上一页。</li>
<li><b>长按</b> 任意位置：打开菜单，可选择书籍、字体、字号和行距。</li>
<li><b>右上角：</b> 添加或移除书签。</li>
<li><b>左上角：</b> 书签列表。</li></ul>
<p>阅读统计显示在标签上方。</p>"""),
 ("您的文件", """<p>将书籍复制到 SD 卡的任意文件夹。长按，选择<b>打开书籍</b>，然后浏览存储卡或内部存储中的文件夹。</p>
<p>格式：EPUB、MOBI、AZW、AZW3、PDF、TXT、HTML 和 FB2。</p>
<p>受 DRM 保护的书籍，以及近期亚马逊购书常用的 KFX 格式，无法打开。</p>
<p>对于 PDF，菜单提供三种模式：整页、去除边距，以及使用所选字体的仅文字模式。</p>"""),
 ("您的胸牌", """<p>在 <b>e-badge</b> 标签中长按，选择图片或 PDF。下次开机时图片仍会保留。</p>
<p>理想尺寸为 540 × 960 像素，并开启<b>全屏</b>。</p>
<p><b>关机并保留胸牌显示</b>不耗电：电子纸会保留图像。</p>"""),
]),
("ko", "한국어", "Paperito 안내서", "목차", [
 ("환영합니다", """<p>Paperito는 M5Stack PaperS3용 전자책 리더이자 디지털 배지입니다.</p>
<p>화면 아래에 <b>e-reader</b>, <b>e-badge</b>, <b>utilities</b> 탭이 있습니다. 탭을 누르면 전환됩니다. 언어는 <b>utilities</b>에서 선택합니다.</p>
<p>계속하려면 이 페이지의 오른쪽을 누르세요.</p>"""),
 ("읽는 방법", """<ul><li><b>오른쪽:</b> 다음 페이지.</li><li><b>왼쪽:</b> 이전 페이지.</li>
<li><b>길게 누르기:</b> 어디서나 메뉴가 열리며 책, 글꼴, 크기, 줄 간격을 선택할 수 있습니다.</li>
<li><b>오른쪽 위 모서리:</b> 책갈피를 추가하거나 제거합니다.</li>
<li><b>왼쪽 위 모서리:</b> 책갈피 목록.</li></ul>
<p>독서 통계는 탭 바로 위에 표시됩니다.</p>"""),
 ("파일", """<p>책을 SD 카드의 원하는 폴더에 복사하세요. 길게 눌러 <b>책 열기</b>를 선택하고 카드나 내부 메모리의 폴더를 살펴보세요.</p>
<p>형식: EPUB, MOBI, AZW, AZW3, PDF, TXT, HTML, FB2.</p>
<p>DRM으로 보호된 책과 최근 Amazon 구매 도서에 흔한 KFX 형식은 열 수 없습니다.</p>
<p>PDF의 경우 메뉴에 전체 페이지, 여백 없는 페이지, 선택한 글꼴로 보는 텍스트만의 세 가지 모드가 있습니다.</p>"""),
 ("배지", """<p><b>e-badge</b> 탭에서 길게 눌러 이미지나 PDF를 선택하세요. 다음에 켤 때도 이미지가 그대로 있습니다.</p>
<p><b>전체 화면</b> 옵션을 켠 540 × 960 픽셀이 가장 좋습니다.</p>
<p><b>배지를 표시한 채 전원 끄기</b>는 배터리를 쓰지 않습니다. 전자 종이가 이미지를 유지합니다.</p>"""),
]),
("ru", "Русский", "Руководство Paperito", "Содержание", [
 ("Добро пожаловать", """<p>Это Paperito, программа для чтения книг и цифровой бейдж для M5Stack PaperS3.</p>
<p>Три вкладки находятся внизу: <b>e-reader</b>, <b>e-badge</b> и <b>utilities</b>. Нажмите на вкладку, чтобы перейти. Язык выбирается в <b>utilities</b>.</p>
<p>Нажмите на правую сторону этой страницы, чтобы продолжить.</p>"""),
 ("Как читать", """<ul><li><b>Правая сторона:</b> следующая страница.</li><li><b>Левая сторона:</b> предыдущая страница.</li>
<li><b>Нажать и удерживать</b> в любом месте: открывает меню с выбором книги, шрифта, размера и интервала строк.</li>
<li><b>Правый верхний угол:</b> добавляет или убирает закладку.</li>
<li><b>Левый верхний угол:</b> список закладок.</li></ul>
<p>Статистика чтения находится прямо над вкладками.</p>"""),
 ("Ваши файлы", """<p>Скопируйте книги на SD-карту в любую папку. Нажмите и удерживайте, выберите <b>Открыть</b> и просмотрите папки карты или внутренней памяти.</p>
<p>Форматы: EPUB, MOBI, AZW, AZW3, PDF, TXT, HTML и FB2.</p>
<p>Книги с защитой DRM и в формате KFX, обычном для недавних покупок на Amazon, не открываются.</p>
<p>Для PDF в меню есть три режима: страница целиком, страница без полей и только текст выбранным шрифтом.</p>"""),
 ("Ваш бейдж", """<p>На вкладке <b>e-badge</b> нажмите и удерживайте, чтобы выбрать изображение или PDF. Изображение останется и при следующем включении.</p>
<p>Лучший размер: 540 × 960 пикселей с параметром <b>Полный экран</b>.</p>
<p>Режим <b>Выключить, оставив бейдж</b> не расходует батарею: электронная бумага сохраняет изображение.</p>"""),
]),
]
os.makedirs(f"{ROOT}/data/Paperito Guide", exist_ok=True)
html = lambda lang, t, b: f'<?xml version="1.0" encoding="utf-8"?><html xmlns="http://www.w3.org/1999/xhtml" xml:lang="{lang}"><head><title>{t}</title></head><body><h2>{t}</h2>{b}</body></html>'
for LANG, FILE, TITLE, TOC, CH in GUIDES:
  with zipfile.ZipFile(f"{ROOT}/data/Paperito Guide/{FILE}.epub", "w", zipfile.ZIP_DEFLATED) as z:
      def put(name, text, how=zipfile.ZIP_DEFLATED):
          i = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)); i.compress_type = how; z.writestr(i, text)
      put("mimetype", "application/epub+zip", zipfile.ZIP_STORED)
      put("META-INF/container.xml", '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="c.opf" media-type="application/oebps-package+xml"/></rootfiles></container>')
      ids = range(len(CH))
      put("c.opf", '<?xml version="1.0" encoding="utf-8"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="u"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:identifier id="u">paperito-guia-' + LANG + '</dc:identifier><dc:title>' + TITLE + '</dc:title><dc:language>' + LANG + '</dc:language><meta property="dcterms:modified">2026-01-01T00:00:00Z</meta></metadata><manifest><item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>'
          + "".join(f'<item id="c{i}" href="c{i}.xhtml" media-type="application/xhtml+xml"/>' for i in ids) + "</manifest><spine>" + "".join(f'<itemref idref="c{i}"/>' for i in ids) + "</spine></package>")
      put("nav.xhtml", '<?xml version="1.0" encoding="utf-8"?><html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><head><title>' + TOC + '</title></head><body><nav epub:type="toc"><ol>'
          + "".join(f'<li><a href="c{i}.xhtml">{CH[i][0]}</a></li>' for i in ids) + "</ol></nav></body></html>")
      for i in ids: put(f"c{i}.xhtml", html(LANG, *CH[i]))
