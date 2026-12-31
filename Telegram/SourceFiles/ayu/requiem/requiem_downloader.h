// This is the source code of RequiemGram for Desktop.
#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>
#include <functional>

namespace Ayu::Requiem {

struct DownloadResult {
	enum class MediaType {
		None,
		Video,
		Photo,
		Document,
	};

	bool ok = false;
	MediaType type = MediaType::None;
	QStringList files;
	QString error;
};

using DownloadCallback = std::function<void(const DownloadResult &)>;

void ResolveAndDownloadAsync(const QString &rawUrl, DownloadCallback callback);

} // namespace Ayu::Requiem
