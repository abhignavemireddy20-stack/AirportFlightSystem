#ifndef FILE_HANDLER_H
#define FILE_HANDLER_H

#include "Flight.h"
#include <vector>
#include <string>
#include <fstream>
#include <filesystem>
#include <iostream>

class FileHandler {
private:
    std::string flightsFilePath;
    std::string historyFilePath;

    void ensureParentDirectory(const std::string& path) const {
        try {
            std::filesystem::path p(path);
            if (p.has_parent_path()) {
                std::filesystem::create_directories(p.parent_path());
            }
        } catch (const std::exception& e) {
            std::cerr << "[FileHandler] Directory warning: " << e.what() << "\n";
        }
    }

public:
    FileHandler(const std::string& flightsPath = "data/flights.txt",
                const std::string& historyPath = "data/flight_history.txt")
        : flightsFilePath(flightsPath), historyFilePath(historyPath) {}

    const std::string& getFlightsPath() const { return flightsFilePath; }
    const std::string& getHistoryPath() const { return historyFilePath; }

    std::vector<Flight> loadFlights() const {
        std::vector<Flight> flights;
        std::ifstream fin(flightsFilePath);
        if (!fin.is_open()) {
            return flights;
        }
        std::string line;
        while (std::getline(fin, line)) {
            Flight f;
            if (Flight::fromCsvLine(line, f)) {
                flights.push_back(f);
            }
        }
        fin.close();
        return flights;
    }

    bool saveFlights(const std::vector<Flight>& flights) const {
        ensureParentDirectory(flightsFilePath);
        std::string tmpPath = flightsFilePath + ".tmp";
        std::ofstream fout(tmpPath, std::ios::trunc);
        if (!fout.is_open()) {
            std::cerr << "[FileHandler] Failed to open " << tmpPath << " for writing\n";
            return false;
        }
        fout << "# Flight Persistence File (CSV format)\n";
        fout << "# Columns: id,flightNumber,airline,source,destination,departureTime,arrivalTime,aircraftType,priority,status,sequenceNumber,gate,emergencyNote,createdAt,processedAt\n";
        for (const auto& f : flights) {
            fout << f.toCsvLine() << "\n";
        }
        fout.close();

        std::error_code ec;
        std::filesystem::rename(tmpPath, flightsFilePath, ec);
        if (ec) {
            // Fallback direct overwrite on Windows if rename collides
            std::filesystem::remove(flightsFilePath, ec);
            ec.clear();
            std::filesystem::rename(tmpPath, flightsFilePath, ec);
            if (ec) return false;
        }
        return true;
    }

    std::vector<HistoryRecord> loadHistory() const {
        std::vector<HistoryRecord> records;
        std::ifstream fin(historyFilePath);
        if (!fin.is_open()) {
            return records;
        }
        std::string line;
        while (std::getline(fin, line)) {
            HistoryRecord rec;
            if (HistoryRecord::fromCsvLine(line, rec)) {
                records.push_back(rec);
            }
        }
        fin.close();
        return records;
    }

    bool saveHistory(const std::vector<HistoryRecord>& records) const {
        ensureParentDirectory(historyFilePath);
        std::string tmpPath = historyFilePath + ".tmp";
        std::ofstream fout(tmpPath, std::ios::trunc);
        if (!fout.is_open()) {
            std::cerr << "[FileHandler] Failed to open " << tmpPath << " for writing\n";
            return false;
        }
        fout << "# Flight History Log (CSV format)\n";
        fout << "# Columns: recordType,id,flightNumber,airline,source,destination,departureTime,arrivalTime,aircraftType,priority,status,sequenceNumber,gate,emergencyNote,eventTime,remarks\n";
        for (const auto& rec : records) {
            fout << rec.toCsvLine() << "\n";
        }
        fout.close();

        std::error_code ec;
        std::filesystem::rename(tmpPath, historyFilePath, ec);
        if (ec) {
            std::filesystem::remove(historyFilePath, ec);
            ec.clear();
            std::filesystem::rename(tmpPath, historyFilePath, ec);
            if (ec) return false;
        }
        return true;
    }

    bool appendHistoryRecord(const HistoryRecord& record) const {
        ensureParentDirectory(historyFilePath);
        bool exists = std::filesystem::exists(historyFilePath);
        std::ofstream fout(historyFilePath, std::ios::app);
        if (!fout.is_open()) {
            return false;
        }
        if (!exists) {
            fout << "# Flight History Log (CSV format)\n";
            fout << "# Columns: recordType,id,flightNumber,airline,source,destination,departureTime,arrivalTime,aircraftType,priority,status,sequenceNumber,gate,emergencyNote,eventTime,remarks\n";
        }
        fout << record.toCsvLine() << "\n";
        fout.close();
        return true;
    }
};

#endif // FILE_HANDLER_H
