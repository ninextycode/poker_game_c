#pragma once

#include <ios>
#include <ostream>

struct OstreamFormatGuard {
    std::ostream& os;
    std::ios_base::fmtflags flags;
    std::streamsize prec;

    explicit OstreamFormatGuard(std::ostream& s) 
        : os(s), flags(s.flags()), prec(s.precision())
    {}
    
    ~OstreamFormatGuard() {
        os.flags(flags);
        os.precision(prec);
    }
    OstreamFormatGuard(const OstreamFormatGuard&) = delete;
    OstreamFormatGuard& operator=(const OstreamFormatGuard&) = delete;
};

