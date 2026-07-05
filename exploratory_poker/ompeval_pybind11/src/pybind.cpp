#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/functional.h>
#include <pybind11/operators.h>
#include "ompeval/Hand.h"
#include "ompeval/HandEvaluator.h"
#include "ompeval/EquityCalculator.h"
#include "ompeval/CardRange.h"

namespace py = pybind11;
using namespace ompeval;

PYBIND11_MODULE(ompeval_cpp, m) {
    m.doc() = "Python bindings for ompeval poker equity calculator";

    py::class_<Hand>(m, "Hand")
        .def(py::init<unsigned>(), py::arg("card_idx"))
        .def(py::init<std::array<uint8_t,2>>(), py::arg("hole_cards"))
        .def_static("empty", &Hand::empty)
        .def("mask", &Hand::mask,
             "Return 64-bit mask representing cards in this hand")
        .def("suit_count", &Hand::suitCount, py::arg("suit"))
        .def("count", &Hand::count)
        .def("has_flush", &Hand::hasFlush)
        .def("rank_key", &Hand::rankKey)
        .def("flush_key", &Hand::flushKey)
        // Operator overloads
        .def("__iadd__", &Hand::operator+=, py::is_operator())
        .def("__add__", &Hand::operator+, py::is_operator())
        .def("__isub__", &Hand::operator-=, py::is_operator())
        .def("__sub__", &Hand::operator-, py::is_operator())
        .def("__repr__", [](const Hand &h){
            return std::string("<Hand mask=") + std::to_string(h.mask()) + ">";});

    py::class_<HandEvaluator>(m, "HandEvaluator")
        .def(py::init<>())
        .def("evaluate", [](const HandEvaluator &e, const Hand &hand, bool flush_possible){
            py::gil_scoped_release release; // allow other Python threads while evaluating
            if (flush_possible) {
                return e.evaluate<true>(hand);
            } else {
                return e.evaluate<false>(hand);
            }
        }, py::arg("hand"), py::arg("flush_possible")=true,
        "Evaluate a Hand and return 16-bit rank value (higher is better). Releases the GIL during computation. Pass flush_possible=false if a flush is impossible for speed.");

    py::class_<CardRange>(m, "CardRange")
        .def(py::init<>())
        .def(py::init<const std::string &>())
        .def(py::init<const std::vector<std::array<uint8_t,2>> &>())
        .def("combinations", &CardRange::combinations,
             py::return_value_policy::reference_internal)
    .def_static("get_card_mask", &CardRange::getCardMask)
    // .def_static("get_card_mask_from_list", &CardRange::getCardMaskFromVector, py::arg("cards"))
    .def_static("get_card_id", &CardRange::getCardId, py::arg("text"))
    .def_static("get_card_id_list", &CardRange::getCardIdVector, py::arg("text"))
    .def_static("get_card_string", &CardRange::getCardString, py::arg("card_id"))
    .def_static("get_hand_id_pair", &CardRange::getHandIdPair, py::arg("text"))
    .def_static("get_cards_string", &CardRange::getCardsString, py::arg("card_ids"));

    py::class_<EquityCalculator::Results>(m, "EquityResults")
        .def_readonly("players", &EquityCalculator::Results::players)
        .def_property_readonly("equity", [](const EquityCalculator::Results &r){
            return std::vector<double>(r.equity, r.equity + r.players);
        })
        .def_property_readonly("wins", [](const EquityCalculator::Results &r){
            return std::vector<uint64_t>(r.wins, r.wins + r.players);
        })
        .def_property_readonly("ties", [](const EquityCalculator::Results &r){
            return std::vector<double>(r.ties, r.ties + r.players);
        })
        .def_readonly("hands", &EquityCalculator::Results::hands)
        .def_readonly("speed", &EquityCalculator::Results::speed)
        .def_readonly("time", &EquityCalculator::Results::time)
        .def_readonly("stdev", &EquityCalculator::Results::stdev)
        .def_readonly("progress", &EquityCalculator::Results::progress)
        .def_readonly("finished", &EquityCalculator::Results::finished)
        .def("__repr__", [](const EquityCalculator::Results &r){
            return "<EquityResults players=" + std::to_string(r.players) +
                   " hands=" + std::to_string(r.hands) +
                   " finished=" + std::string(r.finished?"true":"false") + ">";});

    py::class_<EquityCalculator>(m, "EquityCalculator")
        .def(py::init<>())
        .def("start", [](EquityCalculator &ec,
                          const std::vector<CardRange> &ranges,
                          uint64_t board_cards,
                          uint64_t dead_cards,
                          bool enumerate_all,
                          double stdev_target,
                          double update_interval,
                          unsigned thread_count,
                          py::object py_callback){
            std::function<void(const EquityCalculator::Results&)> cb = nullptr;
            // If a Python callback is provided, wrap it into a std::function that:
            // 1) Captures the Python object (cb_obj) by value to keep it alive while C++ threads run.
            // 2) Re-acquires the GIL (gil_scoped_acquire) before invoking the Python callable since
            //    the equity calculation executes on worker threads without the GIL.
            // 3) Calls the Python function with the const reference to Results (copied automatically to Python).
            if (!py_callback.is_none()) {
                py::object cb_obj = py_callback; // keep alive
                cb = [cb_obj](const EquityCalculator::Results &res){
                    py::gil_scoped_acquire gil; // safely enter Python world
                    cb_obj(res);                // invoke user callback
                };
            }
            return ec.start(ranges, board_cards, dead_cards, enumerate_all, stdev_target, cb, update_interval, thread_count);
        },
            py::arg("ranges"),
            py::arg("board_cards") = 0ull,
            py::arg("dead_cards") = 0ull,
            py::arg("enumerate_all") = false,
            py::arg("stdev_target") = 5e-5,
            py::arg("update_interval") = 0.2,
            py::arg("thread_count") = 0,
            py::arg("callback") = py::none(),
            "Start equity calculation. Returns False if impossible.")
        .def("stop", &EquityCalculator::stop)
        .def("wait", [](EquityCalculator &ec){
            py::gil_scoped_release release;
            ec.wait();
        }, "Wait for calculation to finish, releasing the GIL during the wait.")
        .def("set_time_limit", &EquityCalculator::setTimeLimit)
        .def("set_hand_limit", &EquityCalculator::setHandLimit)
        .def("get_results", &EquityCalculator::getResults)
        .def_property_readonly("hand_ranges", &EquityCalculator::handRanges,
            py::return_value_policy::reference_internal);

    // Convenience helper: convert list of integers to mask using static helpers
    m.def("ompeval", &EquityCalculator::cardIdxToBitMask<unsigned int>, py::arg("card_idx"));
    // resolve template as unsigned int
    m.def("cards_to_mask", &EquityCalculator::cardsToBitMask<unsigned int>, py::arg("cards"));
}
