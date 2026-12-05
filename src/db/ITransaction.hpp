#pragma once

class ITransaction
{
public:
    virtual ~ITransaction() = default;
    virtual void commit() = 0;
    virtual void rollback() = 0;
};