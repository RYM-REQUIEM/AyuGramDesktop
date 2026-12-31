RequiemGram Desktop (based on AyuGram Desktop v7.6)
====================================================

1. Быстрая настройка AI и загрузчика
------------------------------------
При первом запуске клиент создаст файл:
  tdata/requiem_desktop.json

Вы можете заранее скопировать `requiem_desktop.example.json` в `tdata/requiem_desktop.json`
рядом с `RequiemGram.exe` и вписать свои ключи:
  - `gemini_api_key` — ключ Google Gemini API (по умолчанию `gemini-4-hydrogen`,
    `gemini_thinking_level`: `minimal` | `low` | `medium` | `high`)
  - `groq_api_key` — ключ Groq API (взаимный фоллбэк `Gemini <-> Groq`,
    по умолчанию `llama-3.3-70b-versatile`, старый `mixtral-8x7b-32768` мигрируется автоматически)
  - `custom_cobalt_url` — опционально свой инстанс Cobalt для `/скачать`

Для расширенной поддержки сайтов в `/скачать` (YouTube, Instagram, Reddit и др.)
добавьте `yt-dlp.exe` в `PATH` (или рядом с `RequiemGram.exe`).

2. Команды (EN / RU)
--------------------
  /список | /сп | /помощь | /list | /ls | /help
  /скачать | /ск | /download | /dl <url или ответ>
  /суммаризация | /сум | /summarize | /sum <текст или ответ>
  /калк | /к | /calc | /c <задача или ответ>
  /перевод | /пер | /translate | /tr <текст или ответ>
  /ии | /спроси | /ai | /ask <вопрос или ответ>

3. Тема Frosty Black
--------------------
Перетащите `themes/Frosty Black.tdesktop-theme` в любой чат или откройте её
через Настройки -> Настройки чатов -> Импорт темы.

4. Сборка через GitHub Actions
------------------------------
Workflow: `.github/workflows/build-windows.yml`
  - Автозапуск при пуше в `dev` или тега `v*`, а также вручную через Actions -> Run workflow.
  - Опциональные Repository Secrets:
      TDESKTOP_API_ID
      TDESKTOP_API_HASH
    (если не заданы — используются публичные тестовые/открытые Desktop credentials из docs/building-win.md).
  - Автообновление отключено по умолчанию (`DESKTOP_APP_DISABLE_AUTOUPDATE=ON`).
