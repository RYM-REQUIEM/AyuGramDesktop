// This is the source code of RequiemGram for Desktop.
// Based on AyuGramDesktop — https://github.com/AyuGram/AyuGramDesktop
#pragma once

#include "ayu/libs/json.hpp"

#include <QtCore/QString>
#include <QtCore/QStringList>

namespace Ayu::Requiem {

struct RequiemConfigData {
	QString defaultAiProvider = u"gemini"_q;
	bool mutualFallback = true;

	QString geminiApiKey;
	QString geminiModel = u"gemini-4-hydrogen"_q;
	QString geminiThinkingLevel = u"medium"_q;
	QStringList geminiFallbackModels = {
		u"gemini-3-flash-preview"_q,
		u"gemini-2.5-flash"_q,
	};

	QString groqApiKey;
	QString groqModel = u"llama-3.3-70b-versatile"_q;
	QStringList groqActiveModels = {
		u"llama-3.3-70b-versatile"_q,
		u"llama-3.1-8b-instant"_q,
		u"meta-llama/llama-4-scout-17b-16e-instruct"_q,
		u"qwen/qwen3-32b"_q,
		u"openai/gpt-oss-120b"_q,
	};

	QString customCobaltUrl;
	QStringList cobaltInstances = {
		u"https://api.cobalt.tools"_q,
		u"https://co.wuk.sh"_q,
		u"https://cobalt.api.timelessnesses.me"_q,
	};

	bool silentDownloader = true;
	bool sendVideosUncompressed = true;
	bool disableAutoUpdater = true;
	bool immortalLocalStickers = true;
};

class RequiemConfig final {
public:
	static RequiemConfig &instance();

	void load();
	void save() const;

	[[nodiscard]] const RequiemConfigData &data() const { return _data; }
	RequiemConfigData &mutableData() { return _data; }

	[[nodiscard]] static QString sanitizeGroqModel(const QString &model);
	[[nodiscard]] static QString sanitizeThinkingLevel(const QString &level);

private:
	RequiemConfig();
	RequiemConfigData _data;
};

} // namespace Ayu::Requiem
