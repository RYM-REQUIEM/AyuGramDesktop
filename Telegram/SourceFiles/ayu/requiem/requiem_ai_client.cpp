// This is the source code of RequiemGram for Desktop.
#include "ayu/requiem/requiem_ai_client.h"

#include "ayu/libs/json.hpp"
#include "ayu/requiem/requiem_config.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>
#include <QtCore/QUrl>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

namespace Ayu::Requiem {
namespace {

QNetworkAccessManager &SharedNetwork() {
	static auto *nam = new QNetworkAccessManager(QCoreApplication::instance());
	return *nam;
}

QString ExtractGeminiText(const nlohmann::json &j) {
	if (j.contains("outputs") && j["outputs"].is_array()) {
		QStringList parts;
		for (const auto &out : j["outputs"]) {
			if (out.contains("type") && out["type"] == "text"
				&& out.contains("text") && out["text"].is_string()) {
				parts.push_back(QString::fromStdString(out["text"].get<std::string>()));
			}
		}
		if (!parts.isEmpty()) {
			return parts.join(u"\n"_q).trimmed();
		}
	}
	if (j.contains("candidates") && j["candidates"].is_array() && !j["candidates"].empty()) {
		const auto &cand = j["candidates"][0];
		if (cand.contains("content") && cand["content"].contains("parts")
			&& cand["content"]["parts"].is_array()) {
			QStringList parts;
			for (const auto &p : cand["content"]["parts"]) {
				if (p.contains("text") && p["text"].is_string()) {
					parts.push_back(QString::fromStdString(p["text"].get<std::string>()));
				}
			}
			return parts.join(QString()).trimmed();
		}
	}
	return {};
}

QString ExtractGroqText(const nlohmann::json &j) {
	if (j.contains("choices") && j["choices"].is_array() && !j["choices"].empty()) {
		const auto &c = j["choices"][0];
		if (c.contains("message") && c["message"].contains("content")
			&& c["message"]["content"].is_string()) {
			return QString::fromStdString(c["message"]["content"].get<std::string>()).trimmed();
		}
	}
	return {};
}

void CallGeminiModelList(
	const QString &apiKey,
	const QStringList &models,
	int index,
	const QString &thinkingLevel,
	const QString &systemPrompt,
	const QString &userPrompt,
	AiCallback callback);

void CallGeminiGenerateContent(
		const QString &apiKey,
		const QStringList &models,
		int index,
		const QString &thinkingLevel,
		const QString &systemPrompt,
		const QString &userPrompt,
		AiCallback callback) {
	const auto model = models[index];
	const auto urlStr = u"https://generativelanguage.googleapis.com/v1beta/models/%1:generateContent?key=%2"_q
		.arg(model, QString::fromLatin1(QUrl::toPercentEncoding(apiKey)));

	nlohmann::json body = {
		{"contents", nlohmann::json::array({
			{
				{"role", "user"},
				{"parts", nlohmann::json::array({{{"text", userPrompt.toStdString()}}})}
			}
		})},
		{"generationConfig", {
			{"thinkingConfig", {{"thinkingLevel", thinkingLevel.toStdString()}}}
		}}
	};
	if (!systemPrompt.trimmed().isEmpty()) {
		body["systemInstruction"] = {
			{"parts", nlohmann::json::array({{{"text", systemPrompt.toStdString()}}})}
		};
	}

	QNetworkRequest req{QUrl(urlStr)};
	req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	req.setTransferTimeout(45000);

	const auto reply = SharedNetwork().post(req, QByteArray::fromStdString(body.dump()));
	QObject::connect(reply, &QNetworkReply::finished, [
		reply,
		apiKey,
		models,
		index,
		model,
		thinkingLevel,
		systemPrompt,
		userPrompt,
		cb = std::move(callback)
	]() mutable {
		const auto raw = reply->readAll();
		const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const auto errStr = reply->errorString();
		reply->deleteLater();

		if (status >= 200 && status < 300) {
			try {
				const auto j = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
				const auto txt = CleanMarkdownForTelegram(ExtractGeminiText(j));
				if (!txt.isEmpty()) {
					cb({true, txt, u"Gemini"_q, model, {}});
					return;
				}
			} catch (...) {
			}
		}
		if (index + 1 < models.size()) {
			CallGeminiModelList(
				apiKey,
				models,
				index + 1,
				thinkingLevel,
				systemPrompt,
				userPrompt,
				std::move(cb));
			return;
		}
		cb({false, {}, u"Gemini"_q, model, u"Gemini HTTP %1: %2"_q.arg(status).arg(errStr)});
	});
}

void CallGeminiModelList(
		const QString &apiKey,
		const QStringList &models,
		int index,
		const QString &thinkingLevel,
		const QString &systemPrompt,
		const QString &userPrompt,
		AiCallback callback) {
	if (index >= models.size()) {
		callback({false, {}, u"Gemini"_q, {}, u"Нет доступных моделей Gemini."_q});
		return;
	}
	const auto model = models[index];

	// Prefer modern /v1beta/interactions endpoint first for Gemini 4 Hydrogen, fallback to :generateContent.
	nlohmann::json interBody = {
		{"model", model.toStdString()},
		{"input", userPrompt.toStdString()},
		{"generation_config", {
			{"thinking_level", thinkingLevel.toStdString()}
		}}
	};
	if (!systemPrompt.trimmed().isEmpty()) {
		interBody["system_instruction"] = systemPrompt.toStdString();
	}

	QNetworkRequest req{QUrl(u"https://generativelanguage.googleapis.com/v1beta/interactions"_q)};
	req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	req.setRawHeader("x-goog-api-key", apiKey.toUtf8());
	req.setTransferTimeout(45000);

	const auto reply = SharedNetwork().post(req, QByteArray::fromStdString(interBody.dump()));
	QObject::connect(reply, &QNetworkReply::finished, [
		reply,
		apiKey,
		models,
		index,
		model,
		thinkingLevel,
		systemPrompt,
		userPrompt,
		cb = std::move(callback)
	]() mutable {
		const auto raw = reply->readAll();
		const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		reply->deleteLater();

		if (status >= 200 && status < 300) {
			try {
				const auto j = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
				const auto txt = CleanMarkdownForTelegram(ExtractGeminiText(j));
				if (!txt.isEmpty()) {
					cb({true, txt, u"Gemini"_q, model, {}});
					return;
				}
			} catch (...) {
			}
		}
		CallGeminiGenerateContent(
			apiKey,
			models,
			index,
			thinkingLevel,
			systemPrompt,
			userPrompt,
			std::move(cb));
	});
}

void CallGeminiAsync(
		const QString &modelOverride,
		const QString &systemPrompt,
		const QString &userPrompt,
		AiCallback callback) {
	const auto cfg = RequiemConfig::instance().data();
	if (cfg.geminiApiKey.trimmed().isEmpty()) {
		callback({false, {}, u"Gemini"_q, {}, u"Gemini API key не задан в tdata/requiem_desktop.json"_q});
		return;
	}
	const auto primary = modelOverride.isEmpty() ? cfg.geminiModel : modelOverride;
	QStringList models;
	models.push_back(primary);
	for (const auto &fb : cfg.geminiFallbackModels) {
		if (!fb.trimmed().isEmpty() && !models.contains(fb)) {
			models.push_back(fb);
		}
	}
	const auto thinking = RequiemConfig::sanitizeThinkingLevel(cfg.geminiThinkingLevel);
	CallGeminiModelList(
		cfg.geminiApiKey,
		models,
		0,
		thinking,
		systemPrompt,
		userPrompt,
		std::move(callback));
}

void CallGroqAsync(
		const QString &modelOverride,
		const QString &systemPrompt,
		const QString &userPrompt,
		AiCallback callback) {
	const auto cfg = RequiemConfig::instance().data();
	if (cfg.groqApiKey.trimmed().isEmpty()) {
		callback({false, {}, u"Groq"_q, {}, u"Groq API key не задан в tdata/requiem_desktop.json"_q});
		return;
	}
	const auto model = RequiemConfig::sanitizeGroqModel(
		modelOverride.isEmpty() ? cfg.groqModel : modelOverride);

	nlohmann::json messages = nlohmann::json::array();
	if (!systemPrompt.trimmed().isEmpty()) {
		messages.push_back({{"role", "system"}, {"content", systemPrompt.toStdString()}});
	}
	messages.push_back({{"role", "user"}, {"content", userPrompt.toStdString()}});

	nlohmann::json body = {
		{"model", model.toStdString()},
		{"messages", messages},
		{"temperature", 0.6}
	};

	QNetworkRequest req{QUrl(u"https://api.groq.com/openai/v1/chat/completions"_q)};
	req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	req.setRawHeader("Authorization", (u"Bearer "_q + cfg.groqApiKey).toUtf8());
	req.setTransferTimeout(45000);

	const auto reply = SharedNetwork().post(req, QByteArray::fromStdString(body.dump()));
	QObject::connect(reply, &QNetworkReply::finished, [
		reply,
		model,
		cb = std::move(callback)
	]() mutable {
		const auto raw = reply->readAll();
		const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const auto errStr = reply->errorString();
		reply->deleteLater();

		if (status >= 200 && status < 300) {
			try {
				const auto j = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
				const auto txt = CleanMarkdownForTelegram(ExtractGroqText(j));
				if (!txt.isEmpty()) {
					cb({true, txt, u"Groq"_q, model, {}});
					return;
				}
			} catch (...) {
			}
		}
		cb({false, {}, u"Groq"_q, model, u"Groq HTTP %1: %2"_q.arg(status).arg(errStr)});
	});
}

} // namespace

QString CleanMarkdownForTelegram(const QString &raw) {
	auto text = raw.trimmed();
	text.replace(QRegularExpression(u"^#{1,6}\\s*(.+)$"_q, QRegularExpression::MultilineOption), u"**\\1**"_q);
	text.replace(QRegularExpression(u"^>\\s*"_q, QRegularExpression::MultilineOption), u"💡 "_q);
	text.replace(QRegularExpression(u"^[\\*\\-]\\s+"_q, QRegularExpression::MultilineOption), u"• "_q);
	return text;
}

void QueryAiAsync(
		const QString &systemPrompt,
		const QString &userPrompt,
		const QString &overrideModel,
		AiCallback callback) {
	const auto cfg = RequiemConfig::instance().data();
	const auto useGroqFirst = (cfg.defaultAiProvider.toLower() == u"groq"_q);
	const auto mutualFallback = cfg.mutualFallback;

	auto onPrimary = [
		systemPrompt,
		userPrompt,
		useGroqFirst,
		mutualFallback,
		callback = std::move(callback)
	](const AiResult &res) mutable {
		if (res.ok || !mutualFallback) {
			callback(res);
			return;
		}
		if (useGroqFirst) {
			CallGeminiAsync(QString(), systemPrompt, userPrompt, [
				res,
				cb = std::move(callback)
			](const AiResult &fb) {
				cb(fb.ok ? fb : res);
			});
		} else {
			CallGroqAsync(QString(), systemPrompt, userPrompt, [
				res,
				cb = std::move(callback)
			](const AiResult &fb) {
				cb(fb.ok ? fb : res);
			});
		}
	};

	if (useGroqFirst) {
		CallGroqAsync(overrideModel, systemPrompt, userPrompt, std::move(onPrimary));
	} else {
		CallGeminiAsync(overrideModel, systemPrompt, userPrompt, std::move(onPrimary));
	}
}

} // namespace Ayu::Requiem
