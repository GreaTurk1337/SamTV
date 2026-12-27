#pragma once
#include <QObject>

// Turns HDR on in Windows for HDR video and back off afterwards.
class System : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    ~System() override { setHdr(false); }
    void setHdr(bool on);  // does nothing when the display has no HDR or the user keeps it on
private:
    bool m_hdr = false;
};
