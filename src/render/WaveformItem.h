#pragma once

#include <QColor>
#include <QQuickItem>
#include <QVariantList>

#include <vector>

class WaveformItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QVariantList bars READ bars WRITE setBars NOTIFY barsChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY appearanceChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY appearanceChanged)
    Q_PROPERTY(QColor barColor READ barColor WRITE setBarColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor mutedBarColor READ mutedBarColor WRITE setMutedBarColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor centerLineColor READ centerLineColor WRITE setCenterLineColor NOTIFY appearanceChanged)
    Q_PROPERTY(QVariantList volumeEnvelope READ volumeEnvelope WRITE setVolumeEnvelope NOTIFY appearanceChanged)

public:
    explicit WaveformItem(QQuickItem* parent = nullptr);

    QVariantList bars() const { return barsVariant_; }
    void setBars(const QVariantList& bars);

    double volume() const { return volume_; }
    void setVolume(double v);

    bool muted() const { return muted_; }
    void setMuted(bool m);

    QColor barColor() const { return barColor_; }
    void setBarColor(const QColor& c);

    QColor mutedBarColor() const { return mutedBarColor_; }
    void setMutedBarColor(const QColor& c);

    QColor centerLineColor() const { return centerLineColor_; }
    void setCenterLineColor(const QColor& c);

    QVariantList volumeEnvelope() const { return envelopeVariant_; }
    void setVolumeEnvelope(const QVariantList& env);

signals:
    void barsChanged();
    void appearanceChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;

private:
    QVariantList barsVariant_;
    std::vector<float> bars_;
    QVariantList envelopeVariant_;
    std::vector<float> envelope_;
    double volume_ = 1.0;
    bool muted_ = false;
    QColor barColor_{QStringLiteral("#5eead4")};
    QColor mutedBarColor_{QStringLiteral("#52525b")};
    QColor centerLineColor_{QStringLiteral("#22ffffff")};
};
