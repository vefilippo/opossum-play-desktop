#pragma once

#include <QObject>

#include <Limelight.h>

class NvComputer;
class NvApp;

// In the place of the app's Session, which needs the decoders, SDL's video and the input. The models
// only make one.
class Session : public QObject
{
    Q_OBJECT

public:
    Session(NvComputer* computer, NvApp& app);

    NvComputer* const computer;
    const int appId;
};
