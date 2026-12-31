// This is the source code of RequiemGram for Desktop.
#include "ayu/requiem/requiem_config.h"

#include "core/application.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QSaveFile>

namespace Ayu::Requiem {
namespace {

QString ConfigPath() {
	return cWorkingDir() + u"tdata/requiem_desktop.json"_q;
}

} // namespace

RequiemConfig &RequiemConfig::instance() {
	static RequiemConfig inst;
	return inst;
}

RequiemConfig::RequiemConfig() {
	load();
}

QString RequiemConfig::sanitizeGroqModel(const QString &model) {
	const auto trimmed = model.trimmed();
	if (trimmed.isEmpty() || trimmed == u"mixtral-8x7b-32768"_q) {
		return u"llama-3.3-70b-versatile"_q;
	}
	return trimmed;
}

QString RequiemConfig::sanitizeThinkingLevel(const QString &level) {
	const auto lower = level.trimmed().toLower();
	if (lower == u"minimal"_q
		|| lower == u"low"_q
		|| lower == u"medium"_q
		|| lower == u"high"_q) {
		return lower;
	}
	return u"medium"_q;
}

void RequiemConfig::load() {
	const auto path = ConfigPath();
	QFile file(path);
	if (!file.exists()) {
		save();
		return;
	}
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	try {
		const auto raw = file.readAll();
		if (raw.isEmpty()) {
			return;
		}
		const auto j = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
		if (j.contains("default_ai_provider") && j["default_ai_provider"].is_string()) {
			_data.defaultAiProvider = QString::fromStdString(j["default_ai_provider"].get<std::string>());
		}
		if (j.contains("mutual_fallback") && j["mutual_fallback"].is_boolean()) {
			_data.mutualFallback = j["mutual_fallback"].get<bool>();
		}
		if (j.contains("gemini_api_key") && j["gemini_api_key"].is_string()) {
			_data.geminiApiKey = QString::fromStdString(j["gemini_api_key"].get<std::string>());
		}
		if (j.contains("gemini_model") && j["gemini_model"].is_string()) {
			const auto m = QString::fromStdString(j["gemini_model"].get<std::string>()).trimmed();
			if (!m.isEmpty()) {
				_data.geminiModel = m;
			}
		}
		if (j.contains("gemini_thinking_level") && j["gemini_thinking_level"].is_string()) {
			_data.geminiThinkingLevel = sanitizeThinkingLevel(
				QString::fromStdString(j["gemini_thinking_level"].get<std::string>()));
		}
		if (j.contains("groq_api_key") && j["groq_api_key"].is_string()) {
			_data.groqApiKey = QString::fromStdString(j["groq_api_key"].get<std::string>());
		}
		if (j.contains("groq_model") && j["groq_model"].is_string()) {
			_data.groqModel = sanitizeGroqModel(
				QString::fromStdString(j["groq_model"].get<std::string>()));
		}
		if (j.contains("custom_cobalt_url") && j["custom_cobalt_url"].is_string()) {
			_data.customCobaltUrl = QString::fromStdString(j["custom_cobalt_url"].get<std::string>());
		}
		if (j.contains("silent_downloader") && j["silent_downloader"].is_boolean()) {
			_data.silentDownloader = j["silent_downloader"].get<bool>();
		}
		if (j.contains("send_videos_uncompressed") && j["send_videos_uncompressed"].is_boolean()) {
			_data.sendVideosUncompressed = j["send_videos_uncompressed"].get<bool>();
		}
		if (j.contains("disable_auto_updater") && j["disable_auto_updater"].is_boolean()) {
			_data.disableAutoUpdater = j["disable_auto_updater"].get<bool>();
		}
		if (j.contains("immortal_local_stickers") && j["immortal_local_stickers"].is_boolean()) {
			_data.immortalLocalStickers = j["immortal_local_stickers"].get<bool>();
		}
	} catch (...) {
	}
	_data.groqModel = sanitizeGroqModel(_data.groqModel);
	_data.geminiThinkingLevel = sanitizeThinkingLevel(_data.geminiThinkingLevel);
}

void RequiemConfig::save() const {
	try {
		QDir().mkpath(cWorkingDir() + u"tdata"_q);
		nlohmann::json j = {
			{"default_ai_provider", _data.defaultAiProvider.toStdString()},
			{"mutual_fallback", _data.mutualFallback},
			{"gemini_api_key", _data.geminiApiKey.toStdString()},
			{"gemini_model", _data.geminiModel.toStdString()},
			{"gemini_thinking_level", _data.geminiThinkingLevel.toStdString()},
			{"groq_api_key", _data.groqApiKey.toStdString()},
			{"groq_model", _data.groqModel.toStdString()},
			{"custom_cobalt_url", _data.customCobaltUrl.toStdString()},
			{"silent_downloader", _data.silentDownloader},
			{"send_videos_uncompressed", _data.sendVideosUncompressed},
			{"disable_auto_updater", _data.disableAutoUpdater},
			{"immortal_local_stickers", _data.immortalLocalStickers},
		};
		const auto dumped = j.dump(2);
		QSaveFile out(ConfigPath());
		if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
			out.write(dumped.data(), static_cast<qint64>(dumped.size()));
			out.commit();
		}
	} catch (...) {
	}
}

} // namespace Ayu::Requiem
