// This is the source code of RequiemGram for Desktop.
#pragma once

#include <QtCore/QString>
#include <functional>

namespace Ayu::Requiem {

struct AiResult {
	bool ok = false;
	QString text;
	QString providerUsed;
	QString modelUsed;
	QString error;
};

using AiCallback = std::function<void(const AiResult &)>;

void QueryAiAsync(
	const QString &systemPrompt,
	const QString &userPrompt,
	const QString &overrideModel,
	AiCallback callback);

[[nodiscard]] QString CleanMarkdownForTelegram(const QString &raw);

} // namespace Ayu::Requiem
