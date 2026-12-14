#include "gui/orion/OrionTuningIndicatorUi.h"

#include "gui/SpectrumWidget.h"
#include "gui/VfoWidget.h"
#include "gui/orion/OrionTuningIndicatorBar.h"
#include "gui/orion/OrionTuningIndicatorModel.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include <QHash>
#include <QMainWindow>
#include <QPointer>
#include <QTimer>

#include <memory>

namespace AetherSDR {

namespace {
QPointer<orion::TuningIndicatorModel> g_model;
}

void installOrionTuningIndicator(QMainWindow* window, RadioModel* model,
                                 std::function<SliceModel*()> activeSlice)
{
    if (g_model || !window || !model) {
        return;
    }
    auto* indicator = new orion::TuningIndicatorModel(*model, window);
    g_model = indicator;
    auto shown = std::make_shared<QPointer<orion::TuningIndicatorBar>>();
    auto bars = std::make_shared<QHash<VfoWidget*, QPointer<orion::TuningIndicatorBar>>>();

    // Only the active slice's flag shows the bar: the model reads that
    // slice's audio. Blank the bar it was on before.
    const auto apply = [=] {
        orion::TuningIndicatorBar* target = nullptr;
        if (SliceModel* s = model->slice(indicator->sliceId())) {
            for (auto* pan : window->findChildren<SpectrumWidget*>()) {
                if (VfoWidget* vfo = pan->vfoWidget(s->sliceId())) {
                    QPointer<orion::TuningIndicatorBar>& bar = (*bars)[vfo];
                    if (!bar) {
                        bar = new orion::TuningIndicatorBar(vfo);
                        vfo->insertTuningIndicator(bar);
                    }
                    target = bar;
                    break;
                }
            }
        }
        if (*shown && shown->data() != target) {
            (*shown)->setReading({});
        }
        *shown = target;
        if (target) {
            target->setReading(indicator->reading());
        }
    };
    QObject::connect(indicator, &orion::TuningIndicatorModel::readingChanged, window, apply);

    // The active slice moves with the operator's clicks and the band stack.
    auto* follow = new QTimer(indicator);
    follow->setInterval(250);
    QObject::connect(follow, &QTimer::timeout, indicator, [=] {
        indicator->setSlice(activeSlice ? activeSlice() : nullptr);
        apply();   // a flag built after the reading arrives still gets it
    });
    follow->start();
}

void orionTuningIndicatorRtty(bool on, int markHz, int shiftHz, bool lsb)
{
    if (g_model) {
        g_model->setRttyContext(on, markHz, shiftHz, lsb);
    }
}

}  // namespace AetherSDR
