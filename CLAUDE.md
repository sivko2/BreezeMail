# Application

Name: **BreezeMail**
Type: **Private light-weight email client**
Name meaning: *Weightless in motion. Unbroken in privacy.*
Language: **Qt** with C++/QML
Target desktop platform: Windows 11

Follow coding standards mentioned in CODING_STANDARDS.md file.

Made by **Pronic Apps, Roman Verhovšek s.p.**

BreezeMail is a **private, light-weight email client**. It reads mail over IMAP and sends it over SMTP. It is a real client with its own windows: folders, message list, message view and writing are BreezeMail's own QML user interface. It contains no browser engine: mails are cleaned and drawn by Qt's own rich text.

It has an icon (resources/icons/breezemail.svg, breezemail.ico) and an intro image (resources/images/splash.svg). After changing breezemail.svg, build tools/icongen and run it to renew the .ico file and the pictures of the installer.

It supports only secure connections (TLS). A password is never sent unencrypted.

It doesn't store any mail. Only settings, accounts, contacts, API keys and downloaded language models are stored (see STORAGE).

README.md describes the application, the build, the tests and the known gaps for users and developers. Keep it, the help text and this file up to date when behaviour changes.

---

# Requirements

It MUST BE written in Qt using:
* C/C++, and
* QML for user interface with JavaScript inside QMLs when opening windows.

It runs on Windows 11.

---

# Build and test

Build with the Qt 6 (6.8 or newer) MSVC 2022 64-bit kit, CMake and Ninja; the commands are in README.md. New source and QML files must be added to CMakeLists.txt.

* build/release: the application and the CMake target "installer". Every build increases BUILDRUN.
* -DBREEZE_TEST=ON (build/test): unit tests (tests/tst_mail.cpp) for the code that reads data from strangers (MIME, HTML, IMAP, addresses, file names, links), and a test variant of BreezeMail.exe driven by tests/TestDriver.cpp against the local mail server tests/fake_server.py. It uses its own registry key and accepts an extra certificate authority: never ship it. Test builds do not increase BUILDRUN. With BREEZE_TEST_MODEL set it also downloads and uses the real Qwen model from the test server.
* tools/aitest: measures the local language models with 100 made-up mails. Its results are in README.md.
* The first configuration downloads the source of llama.cpp (cmake/Llama.cmake: fixed version and SHA-256).

---

# Installer

Pack it as a simple graphical Windows 11 installer or uninstall it from there.

Install window should appear above all other windows.

Implementation: Inno Setup script (installer/BreezeMail.iss, built by the CMake target "installer"). BreezeMail is installed into C:\Program Files\BreezeMail. Uninstall and upgrade stop a running BreezeMail (first politely with "BreezeMail.exe --quit", then by force). When an older (or any) version is already installed, the installer uninstalls it first (silently with /KEEPSETTINGS: settings, accounts, contacts and language models are kept) and then installs the new version. A real uninstall removes the settings, accounts, contacts and the "Start at login" entry. The downloaded language models are huge: it deletes them only when the user says yes to a question (default No); a silent uninstall keeps them.

Installers are written to installables/ as BreezeMailSetup-v[MAJOR].[MINOR]-b[BUILDRUN].exe.

The installer contains BreezeMail.exe with the Qt runtime deployed by windeployqt the MSVC runtime DLLs, the DLLs and licenses of llama.cpp and of the shader compiler in ggml-vulkan.dll, and the small label model (labels.gguf) with its license. The language models are not in it. It registers BreezeMail as a mail program for mailto: links.

The setup window has 60% of the usual height (HEIGHT_PERCENT in installer/BreezeMail.iss) and the icon in its upper right corner has 10 points of space around it (ICON_SPACING). The text below the header of a page is 6 points lower than usual (HEADER_SPACING).

Show option to run BreezeMail: a "Run BreezeMail" checkbox (unchecked by default) on the last wizard page starts BreezeMail with the installer's administrator rights when Finish is pressed.

---

# Main app

When application starts, it shows an intro dialog for 2 seconds, then puts its icon into the system tray and opens the main window. Started by Windows at login (switch --tray), it stays in the tray.

Pronic Apps logo icon is resources/images/pronic_apps_logo.png (1208x1008, not square: shown small, by height with its aspect ratio kept; used in the intro, the main window status bar and the About dialog).

Closing the main window hides it in the tray; BreezeMail keeps looking for new mail. Exit quits it.

Tray (src/TrayController): the icon shows the number of unread mails. Its menu: Open BreezeMail, New message, Check for new mail, Settings, Help, About, Exit.

Tray notifications are visible for 2 seconds (TrayController::notify; Windows ignores the duration given to showMessage, so a timer takes the notification back with an empty one). New mail is announced for 2 seconds by qml/MailToast.qml. It names only the account, never the sender or subject, because others may see the screen.

Only one instance of BreezeMail can run and only one main window can exist: starting BreezeMail again shows the main window of the running one, also when that one runs with administrator rights (src/SingleInstance). A mailto: address on the command line opens a new message. It uses Material style.

The main window (qml/Main.qml) has the tab "Mailbox" (accounts and folders, message list, message view) and one tab per mail opened by double-click or being written. Other windows are opened once with Main.openWindow; a second request brings the open one to the front. Closing a tab with an unsent mail asks first, because there are no drafts.

Width and height of the main window are 85% of the screen at the first start-up. After that its last size (and whether it was maximized) is used. The window is always centered and fitted to the screen.

Menu items: Settings opens the settings window, Help the help window, About the about dialog and Exit the exit dialog.

---

# About dialog

About menu item shows modal dialog with a title bar that contains: BreezeMail - Private Email Client v[MAJOR].[MINOR]-b[BUILDRUN]

It also shows copyright to: Pronic Apps, Roman Verhovšek s.p.

It also includes BreezeMail icon, the Pronic Apps logo icon (small) and mentions Qt and llama.cpp (with its copyright and license).

MAJOR and MINOR are defined in makefile (CMakeLists.txt: BREEZE_VERSION_MAJOR, BREEZE_VERSION_MINOR). MAJOR is 0. MINOR is 10. BUILDRUN starts from 1 and each time build is done it increases by 1 (stored in buildrun.txt, increased by cmake/BumpBuildRun.cmake). BUILDRUN never resets, also not when MAJOR or MINOR change.

---

# Help dialog

Help menu item shows modal window with a help text on how to use this application.

The help text is written in HTML and stored inside the application (resources/help/help.html, built into the executable, never loaded from the web). The window shows a header, a contents list of the sections (one per \<h2\> heading), the sections as cards, and a Close button at the bottom. Ordinary HTML is shown as rich text; the blocks \<div class="callout tip|note|ok"\>, \<div class="cards"\>, \<div class="defs"\> and \<div class="trust" level="..."\> are drawn as styled components (src/HelpDocument, qml/HelpDialog.qml). Colours follow the light/dark theme through {{name}} placeholders.

---

# Exit dialog

Exit menu item shows a modal YES/NO question dialog asking if you really want to exit.

---

# Settings dialog

Settings menu opens settings modal window with Close button that must stay above main app window.

Values inside settings are stored so at the next application start-up they are back.

Any change automatically propagates to background functionality (signals of src/Settings).

The window contains the following values in that order inside scroll pane (vertical scrollers always on and not overlapping drop boxes):
* Start at login (default: off) - Windows starts BreezeMail in the system tray after login.
* Language (default: the display language of Windows, English when it is not an official language of the European Union) - the 24 official languages of the European Union, each with its own name. Changes the open windows at once.
* Dark mode (default: off) - switches to dark mode.
* Route (default: Direct) - Direct (DNS over HTTPS), Tor Browser, Tor service or custom SOCKS5 (host and port).
* DNS over HTTPS resolver (default: Cloudflare) - Cloudflare or Quad9, used by the direct route.
* Strict TLS 1.3 only (default: off) - when off, TLS 1.2 or newer is accepted.
* Block all remote pictures (default: off) - never loads remote pictures, also not for trusted contacts.
* Under the header "Sync mail": Minutes between checks for new mail (default: 5) - 0 turns the automatic check off.
* Under the header "AI LLM (experimental)": Label mails with (default: Off) - Off, Claude, ChatGPT, a model on this computer or the built-in small model (no key, no download). For a service: the API key and its model (default: claude-opus-5-6, gpt-6.2-sol). For this computer: Qwen 3.5 2B (default), Qwen 3.5 2B Q4 (the same, compressed more: the smallest), Gemma 4 E4B, Ministral 3 3B, EuroLLM 1.7B or Granite 4.2 3B, with Download, Continue, Cancel and Delete.
* Minutes between checks for new mail (default: 5) - 0 turns the automatic check off.
* Label mails with (default: Off) - Off, Claude, ChatGPT, a model on this computer or the built-in small model (no key, no download). For a service: the API key and its model (default: claude-opus-5-6, gpt-6.2-sol). For this computer check LLM table below.

To use local LLM, models can be used depending on computer you have: no video card, video card with 4 GB VRAM, video card with 6 GB VRAM, video card with 8 GB VRAM, video card with 12 GB VRAM or , video card with 16 GB VRAM or more.

| BRAND     | CPU ONLY or min. 4 GB VRAM | min. 6 GB VRAM            | min. 8 GB VRAM                  | min. 12 GB VRAM            | min. 16 GB VRAM            |
| --------- | -------------------------- | ------------------------- | ------------------------------- | -------------------------- | -------------------------- |
| Qwen 3.5  | Qwen 3.5 2B (Q8_0)         | Qwen 3.5 4B (Q6_K)        | Qwen 3.5 9B (Q4_K_M)            | Qwen 3.5 14B (Q4_K_M)      | Qwen 3.5 14B (Q6_K)        |
| Qwen Q4   | Qwen 3.5 2B (Q4_K_M)       | Qwen 3.5 2B (Q4_K_M)      | Qwen 3.5 2B (Q4_K_M)            | Qwen 3.5 2B (Q4_K_M)       | Qwen 3.5 2B (Q4_K_M)       |
| EuroLLM   | EuroLLM-1.7B (Q8_0)        | EuroLLM-1.7B (Q8_0)       | EuroLLM-9B-Instruct (Q4_K_M)    | EuroLLM-9B-Instruct (Q8_0) | EuroLLM-9B-Instruct (Q8_0) |
| Gemma 4   | Gemma 4 E4B-it-qat (Q4_0)  | Gemma 4 E4B-it-qat (Q4_0) | Gemma 4 E4B-it-qat (UD-Q4_K_XL) | Gemma 4 E4B-it (Q8_0)      | Gemma 4 E4B-it (Q8_0)	 |
| Ministral | Ministral 3 3B (Q8_0)      | Ministral 3 3B (Q8_0)     | Ministral 3 8B (Q4_K_M)         | Ministral 3 8B (Q8_0)      | Ministral 3 14B (Q8_0)     |
| Granite   | Granite 4.2 3B (Q8_0)      | Granite 4.2 3B (Q8_0)     | Granite 4.2 3B (Q8_0) a         | Granite 8B (Q8_0)          | Granite 8B (Q8_0)          |

The scroll bar has its own lane on the right side of the scroll pane (ScrollView rightPadding), so it never overlays the settings.

Close button is located in bottom part of the window outside scroller.

---

# Languages

* BreezeMail speaks the 24 official languages of the European Union. src/Translator has their table (CMakeLists.txt: BREEZE_LANGUAGES has the same list without English) and loads the texts. The language of Windows is not stored; only a choice of the user is (registry value Language).
* English is the source: every visible text goes through qsTr or tr, numbers with %n and "(s)". i18n/breezemail_<code>.ts has the translations, i18n/breezemail_en.ts only the English singular and plural.
* The help text is resources/help/help_<code>.html (English: help.html), with the same structure in every language.
* A new or changed text MUST be translated into all languages, in the .ts files and in the help. Then run tools/i18ncheck.py.
* Settings::languageChosen loads the texts before languageChanged is emitted, because QML gets a signal before C++ does. A C++ property with translated text needs a NOTIFY signal that follows languageChanged.
* Dates and sizes use QLocale(). Never store a translated text in a model: open windows must follow the language.
* Texts differ in length: let them wrap, and look at "clipped" in the output of the test variant and at its pictures lang-*.png.
* The product name and the installer stay English. The six labels in the answers of AI services (src/LabelPrompt) are never translated.

---

# Buttons

A click on a button must be visible: use qml/PushButton.qml instead of Button and qml/IconButton.qml instead of ToolButton. They light up and shrink when pressed and fade back. Signs come from the font Segoe Fluent Icons (glyph); one that the font does not have is drawn as an SVG path (drawing, as for Forward original).

---

# Mail

* src/MailEngine: accounts, folders, sending, checks for new mail. The user interface talks to it (Mail in QML) and never to the protocol classes.
* src/ImapClient, src/ImapParser, src/SmtpClient: protocols. src/MailConnection: the encrypted connection of both.
* src/Mime: reads and writes mails. src/MessageView: one open mail for QML.
* src/AccountStore: accounts and the table of known providers (servers, app password notes). Servers of unknown providers are proposed without asking anybody.
* src/MicrosoftSignIn: Outlook.com and Hotmail sign in with the normal browser (OAuth 2.0 with PKCE), so BreezeMail never sees the password. It needs BREEZE_MICROSOFT_CLIENT_ID in CMakeLists.txt (public, not a secret; currently empty, which turns Outlook.com off).
* src/ContactStore: contacts. A contact can be trusted: the remote pictures of its mails are loaded without asking. It has a type: family member, friend, colleague, acquaintance, formal person or other (default, also for contacts stored without one). The type is shown in the contacts window and chooses the type of text in the question about a language model; "Trust sender" keeps it.
* Deleting moves a mail to the trash; in the trash it is deleted for good after a question.
* New mail: when the server reports more mails in the open folder with any answer (ImapClient::folderGrew), the list is read again at once, so it never lags behind the unread count.
* The list shows names only, but adds the address when the name is the user's own (another address of the user), and "To:" in the sent folder.
* Several selected mails (Ctrl+A, Ctrl or Shift and click): the right-click menu of the list opens them in tabs (up to 20, MessageList.maxTabs; the first one is shown), marks them as read or unread (both entries when the selection has read and unread mails), flags, moves and deletes them.
* Moving mails to another folder of the account: button above the mail, right-click menu of the list and the page shown for several selected mails (qml/FolderMenu.qml, Mail.moveMessages).
* Folders can be created, renamed and deleted: right-click menu of a folder in the sidebar, "New folder..." in the menu of the account (qml/FolderDialog.qml, MailEngine::createFolder, renameFolder, deleteFolder). Folders with a purpose (inbox, sent, trash...) are never renamed or deleted. A folder is deleted with its mails for good after a question, and only when it contains no other folder. Renaming changes only the last part of the path; subfolders move along. The client leaves the folder first (ImapClient::leave), changes the subscriptions and reads the folders again; tabs with mails of the old folder are closed (folderGone), because the numbers of its mails may be new.
* Flagging a mail (button above the mail, Ctrl+Shift+G, right-click menu of the list, also for several mails) sets the IMAP flag \Flagged, so other mail programs show it too. If the server refuses it, the old state comes back.
* Forward original (button next to Forward, envelope with a square, Ctrl+Shift+L): same subject, text and attachments, but no "Fwd:" and no original sender, date or recipients.
* Mails are written as plain text.
* Scan (button next to Attach, visible only when Windows knows a scanner; checked at start-up and with every new mail): qml/ScanDialog.qml scans A4 pages from the glass or the document feeder and attaches them as one PDF document. src/ScannerDevice talks to WIA 2.0 in its own thread and receives the pages into memory, never into a file. src/ScanDocument builds the PDF without program name and time. src/Scanner is the QML side. The test variant plays a scanner; with BREEZE_TEST_SCANNER set it also opens the real one without scanning.
* Labels (src/MailLabeler, off by default): Claude, ChatGPT or a model on this computer marks the unread mails among the newest 50 of the open inbox as Reply, Message, Archive, Newsletter, Receipt or Possible spam. qml/MessageList.qml shows them as filled tags: REPLY yellow, OK green (message), ARCHIVE blue, NEWSLETTER purple, RECEIPT brown, SPAM red, and ??? black (white in dark mode) for unread mails of the inbox that were not checked yet. It only marks: no mail is moved, deleted, flagged or changed. Labels are in memory only. src/LabelPrompt builds the requests and accepts nothing but the six words as an answer; src/AiClient talks to the services. A mail the service gives no usable answer for stays without a label. The test variant uses copies of both services in tests/fake_server.py.
* Built-in label model (src/LabelModel, resources/models/labels.gguf, next to BreezeMail.exe): a small encoder (multilingual-e5-small, MIT license, fine-tuned) that llama.cpp runs on the processor only, usually in 0.05 to 0.2 seconds for a mail. It gives a calibrated probability for each of the six labels, shown when the mouse points at the label ("%1 % sure"); the limits of LabelPrompt::choose are the same as for the other models on this computer. It cannot write texts, so MailWriter never offers it. LocalLabeler runs it in its thread. tools/labeltrain trains, calibrates and measures it (steps in README.md); its mails are made up, never use real ones. describe in mails.py must stay a copy of LabelPrompt::describe, and MAX_TOKENS the same in both: after changing one of them the model must be trained again. Improve it only with the development mails, never with the mistakes of final.jsonl or tools/aitest.
* Models on this computer: src/ModelStore has the table of models (fixed revision, size and SHA-256) and downloads them only when the user asks; src/LocalModel runs them with llama.cpp (cmake/Llama.cmake, fixed version) and compares the probabilities of six letters, so a model never writes text for a label; src/LocalLabeler gives it a thread with low priority, frees it (and the built-in label model) after five minutes without labels and texts and takes a mail as a message (the normal case) when the model is less than 60 % sure of archive, newsletter, receipt or spam, or less than 50 % of reply. Qwen 3.5 2B Q4 is a model of its own (id qwen-q4) and is offered in the same size on every computer. A model runs completely on the graphics card (Vulkan) when its free memory is enough, first on one of its own, then on the graphics of the processor, otherwise on the processor (LocalModel::findGpu, LocalLabeler::prepare). While it starts there, the registry has the value GpuStarting with the version; if a faulty driver ends BreezeMail, the value stays and this version keeps to the processor. LocalModel loads ggml-vulkan.dll and ggml-cpu.dll itself, from the folder of BreezeMail only. The DLLs of llama.cpp are delay-loaded, because they need AVX2 and BreezeMail must start without it. After changing the instructions, the examples or a model, measure with tools/aitest; do not tune them to its mails.
* First text by a language model (src/MailWriter, src/DraftPrompt, qml/WriteDialog.qml): Reply, Reply to all and Forward ask whether a language model writes the first text, and the type of text: family, friend, colleague, acquaintance or formal, chosen by the type of the contact (formal for others and strangers). Forward also asks for the recipient, because only then the type is known. The buttons are "Use AI" and "Skip"; Skip is the default. A text area takes short instructions of the user, separated by commas (at most DraftPrompt::MAX_WISHES characters). The question says that this is an experimental feature. The combo box "Message size" has Small (at most 50 words), Medium (default, about 80 to 120 words) and Large (about 180 to 250 words; DraftInput::Size); a local model gets more tokens for a large one. The text is in the language of the original mail: src/MailLanguage lets Windows detect it on this computer (ELS), and the prompt names it as a guess, because small models follow the language of the instructions otherwise. Mails with less than 40 letters are not examined. The question comes only when a model can be used: the downloaded one on this computer or a service with an API key, set up in the settings under "AI LLM (experimental)", also when labels are off; with several of them the question has a box to choose. Forward original never asks. The mail opens at once and the text appears above the signature and the quoted mail; it is never sent by itself. LocalLabeler runs both labels and texts, so the model is in memory only once. "aitest <model> tools/aitest/mails.json 4 write [instructions] [medium|large]" prints texts to judge them by eye; try instructions in another language than the mails.
* "Burn everything" (Ctrl+Shift+Del) signs out, closes all tabs and wipes mails, pictures and unsaved passwords from memory. Exit does the same wipe.

---

# Storage

* Mails, pictures and search results live in memory only. BreezeMail never writes them to disk; attachments are written only where the user saves them, and as a temporary copy when the user opens one (see Attachments). QML and shader disk caches are turned off (src/main.cpp).
* Settings, accounts and contacts are in the registry under HKCU\Software\BreezeMail\BreezeMail. Accounts and contacts are encrypted with Windows DPAPI for the Windows account (Settings::setEncryptedValue), never stored unencrypted. The window size is stored there too (MainWindowWidth, MainWindowHeight, MainWindowMaximized), and the language once the user chose one (Language).
* API keys of AI services are encrypted in the same way (LabelKeyClaude, LabelKeyOpenAi) and never shown again. "Burn everything" keeps them, like the accounts.
* A password (or the Microsoft sign-in) is stored only when the user ticks it; otherwise BreezeMail asks after every start.
* Language models are the only files BreezeMail downloads: %LOCALAPPDATA%\BreezeMail\models. They contain nothing about the user. An upgrade keeps them; a real uninstall asks and keeps them by default.
* Sensitive buffers are zeroed before they are freed (SecureMemory::wipe). Copies inside Qt and in the Windows page file cannot be wiped.

---

# Privacy and security

Application MUST not communicate with other servers than: the user's mail servers, login.microsoftonline.com for Microsoft accounts, the selected DNS over HTTPS resolver, the hosts of remote pictures the user allows, api.anthropic.com or api.openai.com when the user chose that service for labels or for the text of a mail, and huggingface.co with its download servers (*.hf.co) while the user downloads a language model. No telemetry, no update check.

* **Connections:** TLS 1.2 or newer with full certificate checks. After a certificate error there is no way to go on. STARTTLS is mandatory when chosen. TLS session tickets are off for mail connections.
* **Names:** the direct route resolves host names only through DNS over HTTPS (src/DohResolver), never through Windows; Tor and SOCKS5 routes let the proxy resolve them. Every new connection must use the route of Settings.
* **HTML mails:** src/HtmlSanitizer keeps only listed elements, attributes and styles; scripts, forms, frames and style sheets are dropped. Extend the allow-lists with care. It also turns tables that only wrap others into blocks (flattenTables): Qt needs twice the time for every level of nested tables, and newsletters with a dozen levels blocked the window for minutes. Blocks never get a background (Qt paints it over neighbouring tables); it is handed down to the tables inside. After changing this, compare a newsletter before and after by eye. The QML engine itself has no network access (NoNetworkFactory in src/ImageStore), as a second line of defence.
* **Text from strangers** (subjects, names, addresses, file names) is always shown with Text.PlainText, never as HTML.
* **Remote pictures** (src/ImageLoader): loaded only after "Load once" or for trusted contacts; https only, no cookies, no referrer, never into the local network. Tracking pixels and hosts of resources/filters/blocklist.txt (src/RequestFilter; built in, never downloaded) are never loaded.
* **AI services:** nothing is sent until the user chooses a service and saves an API key. Only the sender, the subject, up to 2000 characters of text and three hints (known sender, mailing list, automatic) are sent; never recipients, attachments or the account. The settings must say so. For a first text, which the user confirms for every single mail, it is the name of the sender, the subject, up to 4000 characters of text, the type of text, the message size and the instructions of the user; never addresses, recipients or attachments. The question must say so. Redirects are not followed, so the key stays with the service.
* **Links:** the real website is shown before the browser opens; http becomes https and tracking parameters are removed.
* **Attachments:** saved with the "from the internet" mark (Zone.Identifier). BreezeMail opens a file only after a question (qml/AttachmentDialog.qml) and only the types of Mime::isViewable: PDF, DOCX, PPTX, XLSX, JPG, PNG, GIF, MP4, AVI and MKV; never add a type that can run or hold macros. src/AttachmentOpener writes a read-only copy with the mark to %LOCALAPPDATA%\BreezeMail\opened and gives it to Windows, through explorer.exe when BreezeMail has administrator rights. The copies are deleted by "Burn everything", at exit and at the next start; those in use are tried again.
* **Sent mails** give away nothing about the computer: no program name, computer name or time zone; random Message-ID.
* Data from servers and mails is untrusted: keep size limits and add a test to tests/tst_mail.cpp when a parser changes.

---

# Known gaps

No drafts, no formatted writing, no PGP or S/MIME, no POP3. Outlook.com is off without a client ID. Complex newsletters look simpler than in a browser, and very long mails (hundreds of KB) can hold the window for up to about a second, because Qt lays them out in the user interface thread. The installer is not digitally signed. The translations were made by a language model and not reviewed by native speakers; Qt has its own texts (certificate errors) only in some of the languages. Labels can be wrong, and first texts can be wrong or made up; all models but Gemma write poor texts, above all in smaller languages. EuroLLM is not suited for labels (13 of 100 right). The built-in label model gets 75 % of difficult made-up mails right and misses more than half of well-made spam; its probabilities were calibrated with made-up mails only. Local models need AVX2 and 2.0 GB (Qwen 3.5 2B Q4) to 5.6 GB (Gemma) of free memory.
