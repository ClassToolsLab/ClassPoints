/**
 * @file classrecord.h
 * @brief 班级记录类
 *
 * @author ClassToolsLab
 * @date 2026-05-16
 * @version 2.0.0
 *
 * Copyright 2025-2026 ClassToolsLab
 *
 * This file is part of ClassSuite.
 *
 * ClassSuite is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * ClassSuite is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with ClassSuite. If not, see <https://www.gnu.org/licenses/>.
 */
#ifndef STUDENTRECORDVIEWER_H
#define STUDENTRECORDVIEWER_H
#include<QString>
#include<QFile>
#include<QDir>
#include<QDate>
#include<QTextStream>

struct RecordInfo{
    QString date;
    double delta;
    QString reason;
    QString note;
    int recordType;
    QString rule;
    int week;
    QString memberName;
};
class StudentRecordViewer {
public:
    StudentRecordViewer();
private:
    QVector<RecordInfo> info;
};

#endif // STUDENTRECORDVIEWER_H
