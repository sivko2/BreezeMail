# BreezeMail

**Private, light-weight email client for Windows 11.**
*Weightless in motion. Unbroken in privacy.*

Made by **Pronic Apps, Roman Verhovšek s.p.** with Qt 6 (C++ and QML).

BreezeMail reads mail over IMAP and sends it over SMTP. Mails live in memory only, every connection is
encrypted, and a mail can never load anything from the internet unless you allow it.

## Features

- Several IMAP/SMTP accounts, folders with unread counts, search on the server, flag, archive, junk, move, delete
- Mails open next to the list or in tabs; reply, reply to all, forward, attachments, signatures, contacts with a type (family member, friend, colleague, acquaintance, formal person, other)
- Optional first text when you reply or forward, written by the language model on your computer, Claude or ChatGPT: for family, a friend, a colleague, an acquaintance or formal, chosen by the type of the contact. BreezeMail asks every time and never sends the text by itself. It needs a language model that is set up in Settings under Labels; the labels themselves can stay off
- **Forward original** (envelope with a square) sends a mail on like a new one: same subject, text and attachments, without "Fwd:" and without the original sender
- The list shows names, and also the address when somebody has your own name (for example your other address)
- Scans paper into a PDF attachment when the computer has a scanner (WIA)
- Formatted mails are cleaned with an allow-list and drawn by Qt's own rich text: no browser engine, no scripts; deeply nested newsletters open quickly
- Gmail, iCloud Mail, QQ Mail and Yahoo Mail are predefined: choose the provider, and BreezeMail fills in the servers and
  explains how to get the app password. Many other providers are recognized by the mail address.
- Outlook.com and Hotmail: sign in with your browser (OAuth 2.0 with PKCE), so BreezeMail never sees the password
- Speaks all 24 official languages of the European Union, the help text included. It starts in the language of Windows
  (English when that is another one); choose a different one in Settings, and it changes at once
- Can start when you log in to Windows (Settings, off by default)
- Optional labels for unread mails among the newest 50 of the inbox: REPLY (yellow, expects an answer), ARCHIVE (blue, routine mail),
  NEWSLETTER (purple, news and offers you signed up for), RECEIPT (brown, invoices, receipts and order confirmations), SPAM (red, possible spam), OK (green, every other message) and ??? (black, not checked yet). They come from a small model that is part of BreezeMail (no download, a moment for a mail, and it tells how sure it is), from a language model on your computer (Qwen 3.5 2B, Gemma 4 E4B, Ministral 3 3B, EuroLLM 1.7B or Granite 4.2 3B), or from Claude or ChatGPT with your own API key; off by default, and mails are only marked
- Language models on your computer run on the graphics card when it has enough free memory (Vulkan: AMD, Intel, NVIDIA), otherwise on the processor
- Opens PDF, DOCX, PPTX, XLSX, JPG, PNG, GIF, MP4, AVI and MKV attachments with the program Windows uses for them, after asking; every attachment can be saved
- Select several mails (Ctrl+A, Ctrl or Shift and click) and delete them with Del
- Runs in the system tray with the number of unread mails on the icon, announces new mail for two seconds and shows it in the open list as soon as the server reports it, dark mode, zoom, keyboard shortcuts, `mailto:` links
- **Burn everything**: signs out and wipes mails, pictures and unsaved passwords from memory

## Privacy and security

| Topic | What BreezeMail does |
| --- | --- |
| Storage | Mails, pictures and search results are never written to disk by BreezeMail. The only exception is an attachment you save or open. Settings, accounts and contacts are in the registry (`HKCU\Software\BreezeMail\BreezeMail`); accounts, contacts and API keys are encrypted with Windows DPAPI. Passwords are saved only when you ask for it. |
| Connections | TLS 1.2 or newer (optionally 1.3 only) with full certificate checks. STARTTLS is mandatory when chosen; a password is never sent unencrypted. There is no "continue anyway". |
| Route | Direct with DNS over HTTPS (Cloudflare or Quad9), Tor Browser, Tor service or a SOCKS5 proxy |
| Remote pictures | Not loaded until you press **Load once** or trust the sender. Then: https only, no cookies, no referrer, never into the local network. |
| Trackers | Tracking pixels and pictures of known tracker hosts (`resources/filters/blocklist.txt`) are never loaded |
| Labels (off by default) | With the built-in model or a language model on your computer, no mail leaves it. A language model is downloaded once from Hugging Face, checked against a built-in checksum and stored in `%LOCALAPPDATA%\BreezeMail\models`. When you choose Claude or ChatGPT and save an API key, the sender, the subject and up to 2000 characters of text of the unread mails in the inbox you open (among the newest 50) are sent to Anthropic or OpenAI, and also whether you know the sender and whether the mail is from a mailing list or was sent automatically. Their rules on keeping data apply, and they charge your account there. Recipients and attachments are not sent. |
| Links | The real website is shown before the browser opens; http becomes https; tracking parameters are removed |
| Attachments | Saved and opened with the "from the internet" mark, so SmartScreen and Office protect you. Only documents, pictures and videos of the types above can be opened, never programs or Office files with macros, and only after you agree. For that, a read-only copy is written to `%LOCALAPPDATA%\BreezeMail\opened`; it is deleted when BreezeMail exits, with **Burn everything**, or at the next start when a program still held it. |
| Sent mails | No program name, computer name or time zone; random Message-ID; plain text |
| First text of a mail | Only after you press Yes for this mail. With a model on your computer, the mail does not leave it. Claude or ChatGPT get the name of the sender, the subject, up to 4000 characters of text and the type of text, but no addresses, recipients or attachments. |
| Servers contacted | Your mail servers, `login.microsoftonline.com` for Microsoft accounts, the DNS over HTTPS resolver, the hosts of pictures you allow, `api.anthropic.com` or `api.openai.com` if you choose them for labels or for the text of a mail, and Hugging Face (`huggingface.co`, `*.hf.co`) while you download a language model. Nothing else. Windows contacts a network scanner when you scan. |

## Known gaps

- Outlook.com and Hotmail need a Microsoft client ID in the build (see *Outlook.com* below); without it they are turned off.
  Microsoft 365 accounts of companies are untested, and many companies block IMAP.
- Gmail, iCloud, Yahoo, AOL and Fastmail need an app password, QQ Mail an authorization code.
- No drafts, no formatted writing, no PGP or S/MIME, no POP3.
- Complex newsletters look simpler than in a browser, because Qt's rich text knows only part of HTML and CSS.
  Tables that only wrap other tables are shown as plain blocks, so that newsletters open quickly; some spacing gets lost.
- Very long mails (hundreds of KB) can hold the window for up to about a second.
- Memory is wiped where BreezeMail controls it. Copies inside Qt and in the Windows page file cannot be wiped; use BitLocker.
- The first text of a language model can be wrong or made up. All models but Gemma 4 E4B write poor texts, above all in smaller languages. EuroLLM 1.7B often answers in English.
- Labels are guesses of a language model and can be wrong. They are not kept after BreezeMail exits, so mails that are still unread are labelled again after the next start; a service then charges them again.
- Smaller models sometimes take a fake invoice or parcel fee for a real one and mark it RECEIPT. A label says nothing about whether a mail is genuine.
- The built-in label model recognises only about four of ten well-made spam mails; the others mostly look like routine mail or newsletters to it. How sure it is was measured with made-up mails; with real mails the numbers can be off.
- EuroLLM 1.7B is not suited for labels: it gets only about one in eight right (see *Test*), and is so unsure that BreezeMail marks nearly every mail OK.
- Models on your computer need a processor with AVX2 and 2.1 GB (EuroLLM), 2.3 GB (Qwen), 4.2 GB (Granite), 4.3 GB (Ministral) or 5.6 GB (Gemma) of free memory. On the processor they take one to about thirty seconds to label a mail, and a first text can take a minute or longer; a graphics card is several times faster. The first start on a graphics card can take half a minute, because its driver prepares the programs.
- If BreezeMail ends while a model starts on the graphics card (for example because of a faulty driver), this version uses the processor from then on. To try the graphics card again, delete the value `GpuStarting` in `HKCU\Software\BreezeMail\BreezeMail`.
- A program that shows an opened attachment may remember its name or keep a copy; BreezeMail cannot delete those. Mails the model is not sure enough about are marked OK, like ordinary messages.
- The translations were made by a language model and have not been reviewed by native speakers.
- Some explanations come from Qt or Windows, for example of certificate errors. Qt does not have them in Greek, Estonian, Irish, Lithuanian,
  Maltese, Portuguese, Romanian and Slovenian, so they are English there. The installer speaks English only.
- The installer is not digitally signed, so SmartScreen may warn about it.

## Install

Run the newest `installables/BreezeMailSetup-v*.exe`. It installs to `C:\Program Files\BreezeMail`. An installed
version is replaced; settings, accounts, contacts and
downloaded language models are kept. Uninstalling removes them. To open `mailto:` links with
BreezeMail, choose it under *Windows Settings > Apps > Default apps*.

## Build

Needed: Visual Studio 2022 (C++), Qt 6.8 or newer for *MSVC 2022 64-bit*, CMake, Ninja, and
[Inno Setup 6](https://jrsoftware.org/isinfo.php) for the installer.

In an *x64 Native Tools Command Prompt for VS 2022*:

```bat
set PATH=C:\Qt\6.12.1\msvc2022_64\bin;C:\Qt\Tools\CMake_64\bin;C:\Qt\Tools\Ninja;%PATH%
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
cmake --build build/release --target installer
```

The first configuration downloads the source of llama.cpp and the Vulkan headers, and the first build the source of the shader compiler
(fixed versions and checksums, see `cmake/Llama.cmake`). The Vulkan SDK is not needed.

The installer is written to `installables/`. The version is `v[MAJOR].[MINOR]-b[BUILDRUN]`: MAJOR and MINOR are set in
`CMakeLists.txt`, BUILDRUN is in `buildrun.txt` and grows with every build.

After changing `resources/icons/breezemail.svg`, build `tools/icongen` and run it to renew the `.ico` file and the
pictures of the installer.

## Translations

English is the language of the source. `i18n/breezemail_<code>.ts` has the texts of the user interface,
`resources/help/help_<code>.html` the help text; `i18n/breezemail_en.ts` has only the singular and plural forms.
All of them are built into `BreezeMail.exe`. After changing a text:

1. `cmake --build build/release --target update_translations` adds the new texts to the `.ts` files.
2. Translate them (Qt Linguist or a text editor), and change the help text in every language.
3. `python tools/i18ncheck.py` reports missing texts, wrong placeholders and plural forms, and help texts with a different structure.

## Outlook.com

Microsoft lets only registered programs open Outlook.com mailboxes. Register BreezeMail once:

1. Sign in to the [Microsoft Entra admin center](https://entra.microsoft.com) and open *App registrations > New registration*.
   Microsoft may ask you to create a free Azure account (directory) first.
2. Name: `BreezeMail`. Supported account types: *Any Entra ID Tenant + Personal Microsoft accounts*.
3. Redirect URI: choose *Public client/native (mobile & desktop)* and enter `http://localhost`.
4. After registering, open *Authentication* and allow *public client flows*. Do not create a client secret.
5. Copy the *Application (client) ID* into `BREEZE_MICROSOFT_CLIENT_ID` in `CMakeLists.txt` and build again.

The ID is public and may be in the source. BreezeMail asks for three rights only: read mail (IMAP), send mail (SMTP) and stay
signed in. The sign-in is stored only when the user ticks **Stay signed in** (DPAPI encrypted). Users take the rights back in
their Microsoft account, under the apps they gave access to.

The browser does not use BreezeMail's Tor or proxy route.

## Test

```bat
cmake -S . -B build/test -G Ninja -DCMAKE_BUILD_TYPE=Release -DBREEZE_TEST=ON
cmake --build build/test
build\test\tst_mail.exe
```

`tst_mail` covers the code that reads data from strangers: MIME, HTML, IMAP, addresses, file names, links and the
answers of AI services.

With `BREEZE_TEST=ON`, `BreezeMail.exe` is a **test variant that must not be shipped**. It uses its own registry key and
drives its own user interface (`tests/TestDriver.cpp`) against the local mail server `tests/fake_server.py`:

1. Create a test certificate authority and a certificate for `localhost`, e.g. with OpenSSL.
2. Start `python tests/fake_server.py server.pem server.key`.
3. Set `BREEZE_TEST_CA` (the authority's .pem file) and `BREEZE_TEST_OUT` (a folder for screenshots) and start `BreezeMail.exe`.

It also goes through all languages, saves a picture of every window (`lang-*.png`) and lists texts that do not fit (`clipped`).

`BREEZE_TEST_MODEL=1` also downloads the real Qwen model from the test server and uses it; give `fake_server.py` the folder
with the `.gguf` file as third argument. `BREEZE_TEST_STARTTLS=1` uses STARTTLS, and `BREEZE_TEST_ONLINE=1` also checks real certificates on the internet.

`tools/aitest` compares small local language models at labelling mails (made-up mails in Slovenian, English, German and
Croatian). It uses the same code as BreezeMail, but is not part of it: `aitest <model.gguf> tools/aitest/mails.json [threads]`.
It uses the graphics card if it can; `cpu` at the end keeps it on the processor. With `write` after the threads it writes answers instead, to be judged by eye.

| Model | Right of 100 | Processor (4 threads): usual / longest mail | GeForce RTX 3070 Laptop: usual mail |
| --- | --- | --- | --- |
| Built-in label model | 92 | 0.05 to 0.08 s / 0.1 s (2 threads) | not used |
| Gemma 4 E4B (Q4_0) | 96 | not measured again | 0.26 s |
| Ministral 3 3B (Q8_0) | 90 | 2.6 s / 27 s | 0.25 s |
| Qwen 3.5 2B (Q8_0) | 82 | 1.4 s / 12 s | 0.17 s |
| Granite 4.2 3B (Q8_0) | 79 | 3.3 s / 33 s | 0.32 s |
| EuroLLM 1.7B (Q8_0) | 13 | 1.2 s / 8 s | 0.16 s |

The number right is that of the processor (Gemma: graphics card); on the graphics card Qwen got 83, Granite 77 and EuroLLM 12, Ministral the same.
The times are those of version 0.6, which had four labels instead of six; the models then got 98, 92, 86, 84 and 35 right.
Qwen in the smaller Q4_K_M, which older versions used, got 88 with four labels and needed 0.8 s and 7 s. The graphics of the processor (AMD Ryzen 7 5800H)
labelled with Qwen in 0.5 s.

## Label model

`resources/models/labels.gguf` (58 MB) is an encoder with 12 layers, made from multilingual-e5-small (MIT license, based on MiniLM).
It reads the first 256 tokens of a mail and gives one probability for each of the six labels. `tools/labeltrain` makes it, on Windows
with Python 3.12, `torch`, `transformers`, `sentencepiece` and `gguf`. The mails are all made up; real ones are never used.

1. Download [multilingual-e5-small](https://huggingface.co/intfloat/multilingual-e5-small) (revision `614241f622f53c4eeff9890bdc4f31cfecc418b3`).
2. `python prepare.py <its folder> start` removes the tokens of scripts that BreezeMail does not need.
3. `python generate.py <address of llama-server> test 5 development.jsonl` and `... final 3 final.jsonl` let Gemma 4 E4B write mails to test with (then the seed and the languages left out: `1 mt,ga,et,lv,lt,sl`).
4. `python train.py start development.jsonl final.jsonl BreezeMail-labels 16` trains with the mails of `written.txt`, calibrates and measures.
5. `python convert_hf_to_gguf.py BreezeMail-labels --outtype f16 --outfile labels-f16.gguf` (of llama.cpp), then
   `llama-quantize --token-embedding-type q4_0 labels-f16.gguf labels.gguf q8_0`.
6. `aitest labels.gguf tools/aitest/mails.json 2` must give nearly the same numbers as `train.py`.

`final.jsonl` has 286 mails in 18 languages, by another author and from situations that the training does not have. It is the hardest test:

| Model | Right | Calibration error | Mean sureness |
| --- | --- | --- | --- |
| Ministral 3 3B | 78 % | 0.06 | 83 % |
| Built-in label model | 75 % | 0.06 (0.15 before the calibration) | 77 % |
| Qwen 3.5 2B | 57 % | 0.18 | 75 % |

The calibration error is the mean difference between how sure a model is and how often it is right (0 is perfect). For the built-in model
it was measured with a temperature from the other half of the mails. With the easier mails of `tools/aitest` it is too modest (84 % sure,
92 % right, error 0.11). Irish, Estonian, Latvian, Lithuanian, Maltese and Slovenian are not in `final.jsonl`, because Gemma writes them badly;
`tools/aitest` has Slovenian. Do not read the mistakes with `final.jsonl` or `tools/aitest` to improve the training; use `development.jsonl`.

## Source

| Path | Content |
| --- | --- |
| `src/MailEngine` | Accounts, folders, sending, checks for new mail; everything QML talks to |
| `src/ImapClient`, `src/SmtpClient`, `src/MailConnection` | Protocols and the encrypted connection |
| `src/Mime`, `src/ImapParser`, `src/HtmlSanitizer` | Reading untrusted data |
| `src/MessageView`, `src/ImageLoader`, `src/ImageStore` | One open mail and its pictures |
| `src/Scanner`, `src/ScannerDevice`, `src/ScanDocument` | Scanning pages and building the PDF document |
| `src/MailLabeler`, `src/LabelPrompt`, `src/AiClient` | Labels: choice of mails, instructions for the models, Claude and ChatGPT |
| `src/LabelModel`, `resources/models/`, `tools/labeltrain` | Built-in small model for labels, and how it is trained |
| `src/MailWriter`, `src/DraftPrompt` | First text of a mail: instructions for the models and their answers |
| `src/AttachmentOpener` | Temporary copies of attachments for other programs |
| `src/ModelStore`, `src/LocalModel`, `src/LocalLabeler` | Download and use of language models on this computer (llama.cpp) |
| `src/MicrosoftSignIn` | Browser sign-in for Microsoft accounts |
| `src/AccountStore`, `src/ContactStore`, `src/Settings` | What is stored |
| `src/Translator`, `i18n/` | Languages of the user interface |
| `qml/` | User interface (Material style) |
| `resources/` | Icons, intro, help text, tracker list |
| `installer/BreezeMail.iss` | Installer (Inno Setup) |
| `cmake/Llama.cmake` | Fixed version of llama.cpp |
| `tools/aitest`, `tools/icongen`, `tools/i18ncheck.py` | Comparison of language models, icon generator, check of the translations |

The code follows `CODING_STANDARDS.md`.
