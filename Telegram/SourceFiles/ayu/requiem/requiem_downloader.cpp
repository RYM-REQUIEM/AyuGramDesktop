// This is the source code of RequiemGram for Desktop.
#include "ayu/requiem/requiem_downloader.h"

#include "ayu/libs/json.hpp"
#include "ayu/requiem/requiem_config.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QProcess>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>
#include <QtCore/QUrl>
#include <QtCore/QUuid>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <memory>

namespace Ayu::Requiem {
namespace {

constexpr auto kDesktopUA = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/134.0.0.0 Safari/537.36";

QNetworkAccessManager &DlNetwork() {
	static auto *nam = new QNetworkAccessManager(QCoreApplication::instance());
	return *nam;
}

QString TempOutDir() {
	const auto dir = QDir::tempPath() + u"/requiem_dl"_q;
	QDir().mkpath(dir);
	return dir;
}

void DownloadBinaryToTemp(
		const QString &url,
		const QString &ext,
		DownloadResult::MediaType type,
		DownloadCallback cb) {
	QNetworkRequest req{QUrl(url)};
	req.setRawHeader("User-Agent", kDesktopUA);
	req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	req.setTransferTimeout(60000);

	const auto reply = DlNetwork().get(req);
	QObject::connect(reply, &QNetworkReply::finished, [
		reply,
		ext,
		type,
		cb = std::move(cb)
	]() mutable {
		const auto bytes = reply->readAll();
		const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const auto err = reply->errorString();
		reply->deleteLater();

		if (status < 200 || status >= 300 || bytes.size() < 512) {
			cb({false, DownloadResult::MediaType::None, {}, u"Ошибка загрузки медиа (HTTP %1: %2)"_q.arg(status).arg(err)});
			return;
		}
		const auto filePath = u"%1/%2.%3"_q.arg(TempOutDir(), QUuid::createUuid().toString(QUuid::WithoutBraces), ext);
		QFile out(filePath);
		if (!out.open(QIODevice::WriteOnly)) {
			cb({false, DownloadResult::MediaType::None, {}, u"Не удалось записать временный файл."_q});
			return;
		}
		out.write(bytes);
		out.close();
		cb({true, type, {filePath}, {}});
	});
}

void TryYtDlpFallback(const QString &url, DownloadCallback cb) {
	const auto ytDlp = QStandardPaths::findExecutable(u"yt-dlp"_q);
	if (ytDlp.isEmpty()) {
		cb({false, DownloadResult::MediaType::None, {}, u"Не удалось скачать медиа по ссылке (yt-dlp не найден в PATH)."_q});
		return;
	}
	const auto prefix = u"%1/%2"_q.arg(TempOutDir(), QUuid::createUuid().toString(QUuid::WithoutBraces));
	auto proc = new QProcess(QCoreApplication::instance());
	proc->setProgram(ytDlp);
	proc->setArguments({
		u"-f"_q, u"bv*[ext=mp4]+ba[ext=m4a]/b[ext=mp4]/b"_q,
		u"--merge-output-format"_q, u"mp4"_q,
		u"-o"_q, prefix + u".%(ext)s"_q,
		url
	});
	auto sharedCb = std::make_shared<DownloadCallback>(std::move(cb));
	QObject::connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), [proc, prefix, sharedCb](int exitCode, QProcess::ExitStatus) {
		proc->deleteLater();
		auto callback = std::move(*sharedCb);
		if (!callback) {
			return;
		}
		const auto candidateMp4 = prefix + u".mp4"_q;
		if (exitCode == 0 && QFile::exists(candidateMp4)) {
			callback({true, DownloadResult::MediaType::Video, {candidateMp4}, {}});
		} else {
			callback({false, DownloadResult::MediaType::None, {}, u"⚠️ Не удалось скачать медиа по ссылке."_q});
		}
	});
	QObject::connect(proc, &QProcess::errorOccurred, [proc, sharedCb](QProcess::ProcessError) {
		proc->deleteLater();
		auto callback = std::move(*sharedCb);
		if (callback) {
			callback({false, DownloadResult::MediaType::None, {}, u"⚠️ Не удалось запустить yt-dlp."_q});
		}
	});
	proc->start();
}

void TryCobaltAt(
		const QStringList &instances,
		int idx,
		const QString &targetUrl,
		DownloadCallback cb) {
	if (idx >= instances.size()) {
		TryYtDlpFallback(targetUrl, std::move(cb));
		return;
	}
	const auto base = instances[idx].trimmed();
	const auto endpoint = base.endsWith(u'/') ? base : (base + u"/"_q);
	nlohmann::json payload = {
		{"url", targetUrl.toStdString()},
		{"videoQuality", "1080"},
		{"filenameStyle", "basic"}
	};
	QNetworkRequest req{QUrl(endpoint)};
	req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	req.setRawHeader("Accept", "application/json");
	req.setRawHeader("User-Agent", kDesktopUA);
	req.setTransferTimeout(15000);

	const auto reply = DlNetwork().post(req, QByteArray::fromStdString(payload.dump()));
	QObject::connect(reply, &QNetworkReply::finished, [
		reply,
		instances,
		idx,
		targetUrl,
		cb = std::move(cb)
	]() mutable {
		const auto raw = reply->readAll();
		const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		reply->deleteLater();
		if (status >= 200 && status < 300) {
			try {
				const auto j = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
				if (j.contains("url") && j["url"].is_string()) {
					const auto mediaUrl = QString::fromStdString(j["url"].get<std::string>());
					if (!mediaUrl.isEmpty()) {
						DownloadBinaryToTemp(mediaUrl, u"mp4"_q, DownloadResult::MediaType::Video, std::move(cb));
						return;
					}
				}
			} catch (...) {
			}
		}
		TryCobaltAt(instances, idx + 1, targetUrl, std::move(cb));
	});
}

void TryTwitterVx(const QString &url, const QStringList &cobaltFallback, DownloadCallback cb) {
	const QRegularExpression re(u"(?:twitter|x|fxtwitter|vxtwitter|fixupx|fixvx)\\.com/([^/]+/status/\\d+)"_q, QRegularExpression::CaseInsensitiveOption);
	const auto m = re.match(url);
	if (!m.hasMatch()) {
		TryCobaltAt(cobaltFallback, 0, url, std::move(cb));
		return;
	}
	QNetworkRequest req{QUrl(u"https://api.vxtwitter.com/"_q + m.captured(1))};
	req.setRawHeader("User-Agent", kDesktopUA);
	req.setRawHeader("Accept", "application/json");
	req.setTransferTimeout(12000);

	const auto reply = DlNetwork().get(req);
	QObject::connect(reply, &QNetworkReply::finished, [
		reply,
		url,
		cobaltFallback,
		cb = std::move(cb)
	]() mutable {
		const auto raw = reply->readAll();
		const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		reply->deleteLater();
		if (status >= 200 && status < 300) {
			try {
				const auto j = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
				if (j.contains("media_extended") && j["media_extended"].is_array()) {
					for (const auto &item : j["media_extended"]) {
						if (item.contains("url") && item["url"].is_string()) {
							const auto mUrl = QString::fromStdString(item["url"].get<std::string>());
							const auto mType = item.contains("type") && item["type"].is_string()
								? QString::fromStdString(item["type"].get<std::string>())
								: QString();
							if (mType == u"video"_q || mType == u"gif"_q || mUrl.contains(u".mp4"_q)) {
								DownloadBinaryToTemp(mUrl, u"mp4"_q, DownloadResult::MediaType::Video, std::move(cb));
								return;
							}
							DownloadBinaryToTemp(mUrl, u"jpg"_q, DownloadResult::MediaType::Photo, std::move(cb));
							return;
						}
					}
				}
			} catch (...) {
			}
		}
		TryCobaltAt(cobaltFallback, 0, url, std::move(cb));
	});
}

void TryTikWm(const QString &url, const QStringList &cobaltFallback, DownloadCallback cb) {
	const auto encoded = QString::fromLatin1(QUrl::toPercentEncoding(url));
	QNetworkRequest req{QUrl(u"https://www.tikwm.com/api/?url=%1&hd=1"_q.arg(encoded))};
	req.setRawHeader("User-Agent", kDesktopUA);
	req.setTransferTimeout(15000);

	const auto reply = DlNetwork().get(req);
	QObject::connect(reply, &QNetworkReply::finished, [
		reply,
		url,
		cobaltFallback,
		cb = std::move(cb)
	]() mutable {
		const auto raw = reply->readAll();
		const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		reply->deleteLater();
		if (status >= 200 && status < 300) {
			try {
				const auto j = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
				if (j.value("code", -1) == 0 && j.contains("data") && j["data"].is_object()) {
					const auto &d = j["data"];
					std::string play;
					if (d.contains("hdplay") && d["hdplay"].is_string()) {
						play = d["hdplay"].get<std::string>();
					}
					if (play.empty() && d.contains("play") && d["play"].is_string()) {
						play = d["play"].get<std::string>();
					}
					if (!play.empty()) {
						auto qPlay = QString::fromStdString(play);
						if (qPlay.startsWith(u'/')) {
							qPlay = u"https://www.tikwm.com"_q + qPlay;
						}
						DownloadBinaryToTemp(qPlay, u"mp4"_q, DownloadResult::MediaType::Video, std::move(cb));
						return;
					}
				}
			} catch (...) {
			}
		}
		TryCobaltAt(cobaltFallback, 0, url, std::move(cb));
	});
}

} // namespace

void ResolveAndDownloadAsync(const QString &rawUrl, DownloadCallback callback) {
	const auto url = rawUrl.trimmed();
	const auto lower = url.toLower();
	if (url.isEmpty()) {
		callback({false, DownloadResult::MediaType::None, {}, u"⚠️ Укажите ссылку для скачивания."_q});
		return;
	}

	const auto cfg = RequiemConfig::instance().data();
	QStringList cobalts;
	if (!cfg.customCobaltUrl.trimmed().isEmpty()) {
		cobalts.push_back(cfg.customCobaltUrl.trimmed());
	}
	cobalts.append(cfg.cobaltInstances);

	if (lower.endsWith(u".mp4"_q) || lower.endsWith(u".mov"_q) || lower.endsWith(u".webm"_q)) {
		DownloadBinaryToTemp(url, u"mp4"_q, DownloadResult::MediaType::Video, std::move(callback));
		return;
	}
	if (lower.endsWith(u".jpg"_q) || lower.endsWith(u".jpeg"_q) || lower.endsWith(u".png"_q) || lower.endsWith(u".webp"_q)) {
		DownloadBinaryToTemp(url, u"jpg"_q, DownloadResult::MediaType::Photo, std::move(callback));
		return;
	}
	if (lower.contains(u"twitter.com/"_q) || lower.contains(u"x.com/"_q)
		|| lower.contains(u"fxtwitter.com/"_q) || lower.contains(u"vxtwitter.com/"_q)) {
		TryTwitterVx(url, cobalts, std::move(callback));
		return;
	}
	if (lower.contains(u"tiktok.com"_q)) {
		TryTikWm(url, cobalts, std::move(callback));
		return;
	}

	TryCobaltAt(cobalts, 0, url, std::move(callback));
}

} // namespace Ayu::Requiem
