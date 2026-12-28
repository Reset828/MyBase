#ifndef MYBASE_MYSQLWORKDESKREADER_H
#define MYBASE_MYSQLWORKDESKREADER_H

#include "mysqlsettings.h"
#include "workdeskreader.h"

class MySqlWorkDeskReader final : public IWorkDeskReader
{
public:
    explicit MySqlWorkDeskReader(MySqlSettings settings);
    WorkDeskResult read(const WorkDeskRequest& request) const override;

private:
    MySqlSettings settings_;
};

#endif // MYBASE_MYSQLWORKDESKREADER_H
