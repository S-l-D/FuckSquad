#include "algoritm.hpp"

#include <algorithm>
#include <future>
#include <iterator>
#include <limits>
#include <optional>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace tetris {
namespace {

enum class Mode { SkylineHeight, SkylineArea, Hpwl, Combined };

struct Candidate {
  int32_t x;
  int32_t y;
  size_t first_row;
  size_t last_row;
};

struct RowWindow {
  size_t last_row;
  std::vector<FreeInterval> common;
};

int64_t rowTop(const RowDef &row) {
  return int64_t{row.y} + row.height;
}

std::vector<FreeInterval> intersectIntervals(
    const std::vector<FreeInterval> &lhs,
    const std::vector<FreeInterval> &rhs) {
  std::vector<FreeInterval> result;
  size_t i = 0, j = 0;
  while (i < lhs.size() && j < rhs.size()) {
    const auto left = std::max(lhs[i].x_start, rhs[j].x_start);
    const auto right = std::min(lhs[i].x_end, rhs[j].x_end);
    if (left < right) {
      result.push_back({left, right});
    }
    if (lhs[i].x_end < rhs[j].x_end) {
      ++i;
    } else {
      ++j;
    }
  }
  return result;
}

std::optional<RowWindow> findWindow(const DataBase &db, const Cell &cell,
                                   size_t first) {
  const auto &base = db.rows[first];
  const int64_t top = int64_t{base.y} + cell.effectiveHeight();
  if (!base.available || base.free_intervals.empty() ||
      base.y < db.design.bottom_boundary || top > db.design.top_boundary) {
    return std::nullopt;
  }

  RowWindow window{first, {}};
  while (rowTop(db.rows[window.last_row]) < top) {
    const auto next = window.last_row + 1;
    if (!db.params.allow_multistory || next == db.rows.size() ||
        !db.rows[next].available ||
        db.rows[next].y != rowTop(db.rows[window.last_row])) {
      return std::nullopt;
    }

    const auto &previous = window.last_row == first ? base.free_intervals
                                                    : window.common;
    window.common = intersectIntervals(previous, db.rows[next].free_intervals);
    if (window.common.empty()) {
      return std::nullopt;
    }
    window.last_row = next;
  }
  return window;
}

int64_t alignDown(int64_t x, int64_t site) {
  const auto remainder = x % site;
  return x - (remainder < 0 ? remainder + site : remainder);
}

int64_t alignUp(int64_t x, int64_t site) {
  const auto lower = alignDown(x, site);
  return lower == x ? x : lower + site;
}

// Передаёт диапазоны допустимых X на сетке в порядке (Y, X).
// false от посетителя останавливает обход после найденного кандидата.
template <typename Visitor>
void visitWindows(const DataBase &db, const Cell &cell, size_t begin,
                  size_t end, Visitor visit) {
  const auto width = cell.effectiveWidth();
  const int64_t site = std::max<int32_t>(1, db.params.site_width);
  if (width <= 0 || cell.effectiveHeight() <= 0) {
    return;
  }
  // Границы блока ограничивают только стартовые ряды, не высоту окна.
  for (size_t first = begin; first < end; ++first) {
    const auto window = findWindow(db, cell, first);
    if (!window) {
      continue;
    }
    const auto &base = db.rows[first];
    const auto &intervals = window->last_row == first ? base.free_intervals
                                                     : window->common;
    for (const auto &interval : intervals) {
      const auto left = alignUp(interval.x_start, site);
      const auto right = alignDown(int64_t{interval.x_end} - width, site);
      if (left <= right &&
          !visit(Candidate{static_cast<int32_t>(left), base.y, first,
                           window->last_row}, static_cast<int32_t>(right))) {
        return;
      }
    }
  }
}

std::optional<Candidate> findBottomLeft(const DataBase &db, const Cell &cell) {
  std::optional<Candidate> result;
  visitWindows(db, cell, 0, db.rows.size(), [&](Candidate pos, int32_t) {
    result = pos;
    return false;
  });
  return result;
}

struct NetBox {
  int32_t min_x;
  int32_t max_x;
  int32_t min_y;
  int32_t max_y;
  int32_t weight;
};

class HpwlCost {
public:
  HpwlCost(const DataBase &db, const Cell &cell) {
    std::unordered_map<int32_t, size_t> net_to_box;
    for (uint32_t i = 0; i < cell.neighbors.size(); ++i) {
      const auto &link = cell.neighbors[i];
      const auto &pin = db.cells[static_cast<size_t>(link.ID_cell)];
      if (&pin == &cell || !pin.is_placed() || link.weight <= 0) {
        continue;
      }
      // Парсер нумерует реальные цепи с нуля: цепь 0 тоже один BBox.
      const auto [it, inserted] =
          net_to_box.try_emplace(link.number_net, boxes.size());
      if (inserted) {
        boxes.push_back({pin.x, pin.x, pin.y, pin.y, link.weight});
      } else {
        auto &box = boxes[it->second];
        box.min_x = std::min(box.min_x, pin.x);
        box.max_x = std::max(box.max_x, pin.x);
        box.min_y = std::min(box.min_y, pin.y);
        box.max_y = std::max(box.max_y, pin.y);
      }
    }
  }

  bool empty() const { return boxes.empty(); }

  int64_t score(int32_t x, int32_t y, bool incremental) const {
    constexpr auto max = std::numeric_limits<int64_t>::max();
    int64_t total = 0;
    for (const auto &box : boxes) {
      int64_t length = distance(x, box.min_x, box.max_x) +
                       distance(y, box.min_y, box.max_y);
      if (!incremental) {
        length += int64_t{box.max_x} - box.min_x + int64_t{box.max_y} - box.min_y;
      }
      if (length > (max - total) / box.weight) {
        return max;
      }
      total += length * box.weight;
    }
    return total;
  }

  int32_t bestX() const {
    // Вклад цепи по X — взвешенное расстояние до [min_x, max_x].
    // Левая граница минимума суммы — нижняя взвешенная медиана концов.
    std::vector<std::pair<int32_t, uint64_t>> endpoints;
    uint64_t half_weight = 0;
    for (const auto &box : boxes) {
      const auto weight = static_cast<uint64_t>(box.weight);
      endpoints.emplace_back(box.min_x, weight);
      endpoints.emplace_back(box.max_x, weight);
      half_weight += weight;
    }
    std::sort(endpoints.begin(), endpoints.end());
    for (const auto &[x, weight] : endpoints) {
      if (weight >= half_weight) {
        return x;
      }
      half_weight -= weight;
    }
    return 0;
  }

private:
  static int64_t distance(int32_t x, int32_t left, int32_t right) {
    return std::max({int64_t{0}, int64_t{left} - x, int64_t{x} - right});
  }

  std::vector<NetBox> boxes;
};

using Score = std::tuple<int64_t, int32_t, int32_t>;

struct ScoredCandidate {
  Candidate position;
  Score score;
};

void consider(Candidate pos, int64_t cost,
              std::optional<ScoredCandidate> &best) {
  const Score score{cost, pos.y, pos.x};
  if (!best || score < best->score) {
    best = ScoredCandidate{pos, score};
  }
}

template <typename Search>
std::optional<Candidate> searchTwoHalves(size_t row_count,
                                        const Search &search) {
  std::optional<ScoredCandidate> best;
  if (row_count < 2) {
    best = search(0, row_count);
  } else {
    const auto middle = row_count / 2;
    auto upper = std::async(std::launch::async, [&search, middle, row_count] {
      return search(middle, row_count);
    });
    best = search(0, middle);
    const auto upper_best = upper.get();
    if (upper_best && (!best || upper_best->score < best->score)) {
      best = upper_best;
    }
  }
  // Размещение меняется только после завершения обоих поисков.
  return best ? std::optional<Candidate>{best->position} : std::nullopt;
}

std::optional<ScoredCandidate> findHpwlInRows(
    const DataBase &db, const Cell &cell, const HpwlCost &hpwl, int32_t target,
    size_t begin, size_t end) {
  const int64_t site = std::max<int32_t>(1, db.params.site_width);
  std::optional<ScoredCandidate> best;
  visitWindows(db, cell, begin, end, [&](Candidate pos, int32_t right) {
    const auto x = std::clamp(target, pos.x, right);
    const auto left = pos.x;
    pos.x = static_cast<int32_t>(std::max<int64_t>(left, alignDown(x, site)));
    consider(pos, hpwl.score(pos.x, pos.y, true), best);
    const auto upper = std::min<int64_t>(right, alignUp(x, site));
    if (upper != pos.x) {
      pos.x = static_cast<int32_t>(upper);
      consider(pos, hpwl.score(pos.x, pos.y, true), best);
    }
    return true;
  });
  return best;
}

std::optional<Candidate> findHpwl(const DataBase &db, const Cell &cell,
                                 const HpwlCost &hpwl) {
  if (hpwl.empty()) {
    return findBottomLeft(db, cell);
  }
  const auto target = hpwl.bestX();
  return searchTwoHalves(db.rows.size(), [&](size_t begin, size_t end) {
    return findHpwlInRows(db, cell, hpwl, target, begin, end);
  });
}

struct SkylineSegment {
  int32_t left;
  int32_t right;
  int64_t top;
};

using Skyline = std::vector<SkylineSegment>;

void raiseSkyline(Skyline &skyline, const Cell &cell) {
  const int64_t left = cell.x;
  const int64_t right = left + cell.effectiveWidth();
  const int64_t top = int64_t{cell.y} + cell.effectiveHeight();
  Skyline updated;
  updated.reserve(skyline.size() + 2);
  const auto append = [&](int32_t a, int32_t b, int64_t y) {
    if (a >= b) {
      return;
    }
    if (!updated.empty() && updated.back().top == y) {
      updated.back().right = b;
    } else {
      updated.push_back({a, b, y});
    }
  };
  for (const auto &segment : skyline) {
    const auto a = std::max<int64_t>(segment.left, left);
    const auto b = std::min<int64_t>(segment.right, right);
    if (a >= b || top <= segment.top) {
      append(segment.left, segment.right, segment.top);
    } else {
      append(segment.left, static_cast<int32_t>(a), segment.top);
      append(static_cast<int32_t>(a), static_cast<int32_t>(b), top);
      append(static_cast<int32_t>(b), segment.right, segment.top);
    }
  }
  skyline = std::move(updated);
}

std::optional<ScoredCandidate> findMinSkylineAreaInRows(
    const DataBase &db, const Cell &cell, const Skyline &skyline, size_t begin,
    size_t end) {
  const int64_t width = cell.effectiveWidth();
  const int64_t site = std::max<int32_t>(1, db.params.site_width);
  std::optional<ScoredCandidate> best;
  std::vector<int64_t> prefix(skyline.size() + 1, 0);
  size_t last_row = db.rows.size();

  visitWindows(db, cell, begin, end, [&](Candidate pos, int32_t right) {
    const int64_t top = int64_t{pos.y} + cell.effectiveHeight();
    const auto delta = [&](const SkylineSegment &segment) {
      return std::max<int64_t>(0, top - segment.top);
    };
    if (last_row != pos.first_row) {
      for (size_t i = 0; i < skyline.size(); ++i) {
        const auto &segment = skyline[i];
        prefix[i + 1] = prefix[i] +
                        (int64_t{segment.right} - segment.left) * delta(segment);
      }
      last_row = pos.first_row;
    }

    const auto containing = [&](int64_t x) {
      return std::upper_bound(skyline.begin(), skyline.end(), x,
                              [](int64_t value, const SkylineSegment &seg) {
                                return value < seg.right;
                              });
    };
    const auto areaUpTo = [&](int64_t x) {
      const auto it = containing(x);
      const auto sum = prefix[static_cast<size_t>(it - skyline.begin())];
      return it == skyline.end() ? sum : sum + (x - it->left) * delta(*it);
    };

    const auto left = pos.x;
    const auto evaluate = [&](int64_t x) {
      if (x >= left && x <= right) {
        pos.x = static_cast<int32_t>(x);
        consider(pos, areaUpTo(x + width) - areaUpTo(x), best);
      }
    };
    evaluate(left);
    evaluate(right);

    // Между пересечениями края ячейки с границей сегмента стоимость линейна.
    // Достаточно проверить ближайшие узлы сетки к точкам перелома.
    for (const int64_t offset : {int64_t{0}, width}) {
      for (auto it = containing(int64_t{left} + offset);
           it != skyline.end() && it->right <= right + offset; ++it) {
        const int64_t x = it->right - offset;
        evaluate(alignDown(x, site));
        evaluate(alignUp(x, site));
      }
    }
    return true;
  });
  return best;
}

std::optional<Candidate> findMinSkylineArea(const DataBase &db, const Cell &cell,
                                           const Skyline &skyline) {
  return searchTwoHalves(db.rows.size(), [&](size_t begin, size_t end) {
    return findMinSkylineAreaInRows(db, cell, skyline, begin, end);
  });
}

std::optional<Candidate> findCombined(const DataBase &db, const Cell &cell,
                                     const HpwlCost &hpwl, int64_t current_top) {
  const auto tetris = findBottomLeft(db, cell);
  const auto wire = findHpwl(db, cell, hpwl);
  if (!tetris || !wire) {
    return tetris ? tetris : wire;
  }
  const auto score = [&](const Candidate &pos) {
    const auto top = int64_t{pos.y} + cell.effectiveHeight();
    return std::make_tuple(std::max(current_top, top),
                           hpwl.score(pos.x, pos.y, true), pos.y, pos.x);
  };
  return score(*wire) < score(*tetris) ? wire : tetris;
}

std::optional<Mode> selectMode(const std::string &name) {
  if (name == "skyline_height") {
    return Mode::SkylineHeight;
  }
  if (name == "skyline_area") {
    return Mode::SkylineArea;
  }
  if (name == "hpwl") {
    return Mode::Hpwl;
  }
  if (name == "combined") {
    return Mode::Combined;
  }
  return std::nullopt;
}

std::optional<Candidate> findPosition(const DataBase &db, const Cell &cell,
                                     Mode mode, const Skyline &skyline,
                                     int64_t current_top) {
  switch (mode) {
  case Mode::SkylineHeight:
    return findBottomLeft(db, cell);
  case Mode::SkylineArea:
    return findMinSkylineArea(db, cell, skyline);
  case Mode::Hpwl:
    return findHpwl(db, cell, HpwlCost(db, cell));
  case Mode::Combined:
    return findCombined(db, cell, HpwlCost(db, cell), current_top);
  }
  return std::nullopt;
}

void reserveExistingCell(std::vector<RowDef> &rows, const Cell &cell) {
  const int64_t right = int64_t{cell.x} + cell.effectiveWidth();
  const int64_t top = int64_t{cell.y} + cell.effectiveHeight();
  const auto end_x = static_cast<int32_t>(std::min<int64_t>(
      right, std::numeric_limits<int32_t>::max()));
  for (auto &row : rows) {
    if (row.y >= top) {
      break;
    }
    if (rowTop(row) > cell.y) {
      row.occupyInterval(cell.x, end_x);
    }
  }
}

} // namespace

int64_t CalculateHPWL(const Cell &cell, int32_t pos_x, int32_t pos_y,
                      const DataBase &design) {
  return HpwlCost(design, cell).score(pos_x, pos_y, false);
}

bool plasment(DataBase &design) {
  const auto mode = selectMode(design.params.cost_function);
  if (!mode) {
    return false;
  }

  auto &rows = design.getRows();
  std::sort(rows.begin(), rows.end(),
            [](const RowDef &a, const RowDef &b) { return a.y < b.y; });

  auto current_top = int64_t{design.design.bottom_boundary};
  Skyline skyline;
  if (*mode == Mode::SkylineArea) {
    skyline.push_back({design.design.left_boundary, design.design.right_boundary,
                       current_top});
  }

  auto &cells = design.getCells();
  for (const auto &cell : cells) {
    if (cell.isStdCell() && cell.is_placed()) {
      reserveExistingCell(rows, cell);
      current_top = std::max(current_top, int64_t{cell.y} + cell.effectiveHeight());
      if (*mode == Mode::SkylineArea) {
        raiseSkyline(skyline, cell);
      }
    } else if (cell.isBlockage() && *mode == Mode::SkylineArea) {
      raiseSkyline(skyline, cell);
    }
  }

  for (auto &cell : cells) {
    if (!cell.isStdCell() || cell.is_placed()) {
      continue;
    }
    const auto pos = findPosition(design, cell, *mode, skyline, current_top);
    if (!pos) {
      return false;
    }

    const auto right = pos->x + cell.effectiveWidth();
    for (size_t i = pos->first_row; i <= pos->last_row; ++i) {
      rows[i].occupyInterval(pos->x, right);
    }
    cell.setPosition(pos->x, pos->y);
    current_top = std::max(current_top, int64_t{pos->y} + cell.effectiveHeight());
    if (*mode == Mode::SkylineArea) {
      raiseSkyline(skyline, cell);
    }
  }
  return true;
}

} // namespace tetris
