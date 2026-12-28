// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#pragma once

#include <QImage>
#include <QObject>
#include <QRect>
#include <QString>
#include <memory>

class ScrollCaptureSession : public QObject
{
    Q_OBJECT

public:
    explicit ScrollCaptureSession(QObject* parent = nullptr);
    ~ScrollCaptureSession() override;

    // One session per selection, in global physical desktop pixels.
    void start(const QRect& nativeRect);
    void cancel();

signals:
    void finished(const QImage& image);
    void canceled(const QString& reason);

private:
    struct State;
    std::unique_ptr<State> m_state;
};
