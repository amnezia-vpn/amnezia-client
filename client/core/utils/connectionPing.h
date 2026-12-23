#ifndef CONNECTIONPING_H
#define CONNECTIONPING_H

class QHostAddress;

namespace ConnectionPing
{
    int measure(const QHostAddress &address);
}

#endif
