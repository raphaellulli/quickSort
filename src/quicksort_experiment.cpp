#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using u32 = std::uint32_t;
using u64 = std::uint64_t;

struct SplitMix64 {
    u64 state;

    explicit SplitMix64(u64 seed) : state(seed) {}

    u64 next() {
        u64 z = (state += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }

    u32 bounded(u32 upper_exclusive) {
        return static_cast<u32>(next() % upper_exclusive);
    }
};

struct Options {
    int runs = 1000;
    int min_exp = 10;
    int max_exp = 20;
    u64 seed = 20260617ULL;
    std::string out_dir = "data";
    std::string improved = "randomized";
    bool adversary_only = false;
};

struct Aggregate {
    u32 n = 0;
    int exponent = 0;
    int runs = 0;
    long double mean = 0.0L;
    long double stddev = 0.0L;
    u64 min_value = 0;
    u64 max_value = 0;
    long double x_ratio = 0.0L;
};

static void print_usage(const char* program) {
    std::cerr
        << "Usage: " << program
        << " [--runs N] [--min-exp E] [--max-exp E] [--seed S] [--out-dir DIR]"
        << " [--improved randomized|introsort] [--adversary-only]\n";
}

static Options parse_args(int argc, char** argv) {
    Options opts;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto need_value = [&](const std::string& name) -> std::string {
            if (i + 1 >= argc) {
                throw std::runtime_error("Missing value for " + name);
            }
            return argv[++i];
        };

        if (arg == "--runs") {
            opts.runs = std::stoi(need_value(arg));
        } else if (arg == "--min-exp") {
            opts.min_exp = std::stoi(need_value(arg));
        } else if (arg == "--max-exp") {
            opts.max_exp = std::stoi(need_value(arg));
        } else if (arg == "--seed") {
            opts.seed = static_cast<u64>(std::stoull(need_value(arg)));
        } else if (arg == "--out-dir") {
            opts.out_dir = need_value(arg);
        } else if (arg == "--improved") {
            opts.improved = need_value(arg);
        } else if (arg == "--adversary-only") {
            opts.adversary_only = true;
        } else if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            std::exit(0);
        } else {
            throw std::runtime_error("Unknown argument: " + arg);
        }
    }

    if (opts.runs <= 0) {
        throw std::runtime_error("--runs must be positive");
    }
    if (opts.min_exp < 1 || opts.max_exp < opts.min_exp || opts.max_exp > 30) {
        throw std::runtime_error("Invalid exponent range");
    }
    if (opts.improved != "randomized" && opts.improved != "introsort") {
        throw std::runtime_error("--improved must be randomized or introsort");
    }
    return opts;
}

static u64 lomuto_partition(std::vector<int>& values, int left, int right, int& pivot_index) {
    const int pivot = values[right];
    int i = left;
    u64 comparisons = 0;

    for (int j = left; j < right; ++j) {
        ++comparisons;
        if (values[j] <= pivot) {
            std::swap(values[i], values[j]);
            ++i;
        }
    }

    std::swap(values[i], values[right]);
    pivot_index = i;
    return comparisons;
}

static u64 quicksort_original(std::vector<int>& values) {
    if (values.size() < 2) {
        return 0;
    }

    u64 comparisons = 0;
    std::vector<std::pair<int, int>> pending;
    pending.reserve(64);

    int left = 0;
    int right = static_cast<int>(values.size()) - 1;

    while (left < right || !pending.empty()) {
        if (left >= right) {
            const auto interval = pending.back();
            pending.pop_back();
            left = interval.first;
            right = interval.second;
            continue;
        }

        int pivot_index = left;
        comparisons += lomuto_partition(values, left, right, pivot_index);

        const int left_size = pivot_index - left;
        const int right_size = right - pivot_index;

        if (left_size < right_size) {
            if (right_size > 1) {
                pending.push_back({pivot_index + 1, right});
            }
            right = pivot_index - 1;
        } else {
            if (left_size > 1) {
                pending.push_back({left, pivot_index - 1});
            }
            left = pivot_index + 1;
        }
    }

    return comparisons;
}

static u64 quicksort_randomized(std::vector<int>& values, SplitMix64& rng) {
    if (values.size() < 2) {
        return 0;
    }

    u64 comparisons = 0;
    std::vector<std::pair<int, int>> pending;
    pending.reserve(64);

    int left = 0;
    int right = static_cast<int>(values.size()) - 1;

    while (left < right || !pending.empty()) {
        if (left >= right) {
            const auto interval = pending.back();
            pending.pop_back();
            left = interval.first;
            right = interval.second;
            continue;
        }

        const int pivot_index_random = left + static_cast<int>(rng.bounded(static_cast<u32>(right - left + 1)));
        std::swap(values[pivot_index_random], values[right]);

        int pivot_index = left;
        comparisons += lomuto_partition(values, left, right, pivot_index);

        const int left_size = pivot_index - left;
        const int right_size = right - pivot_index;

        if (left_size < right_size) {
            if (right_size > 1) {
                pending.push_back({pivot_index + 1, right});
            }
            right = pivot_index - 1;
        } else {
            if (left_size > 1) {
                pending.push_back({left, pivot_index - 1});
            }
            left = pivot_index + 1;
        }
    }

    return comparisons;
}

static void sift_down(std::vector<int>& values, int left, int heap_size, int root, u64& comparisons) {
    while (true) {
        const int child = 2 * root + 1;
        if (child >= heap_size) {
            return;
        }

        int swap_index = child;
        if (child + 1 < heap_size) {
            ++comparisons;
            if (values[left + child] < values[left + child + 1]) {
                swap_index = child + 1;
            }
        }

        ++comparisons;
        if (values[left + root] < values[left + swap_index]) {
            std::swap(values[left + root], values[left + swap_index]);
            root = swap_index;
        } else {
            return;
        }
    }
}

static u64 heapsort_range(std::vector<int>& values, int left, int right) {
    const int heap_size = right - left + 1;
    if (heap_size < 2) {
        return 0;
    }

    u64 comparisons = 0;

    for (int start = heap_size / 2 - 1; start >= 0; --start) {
        sift_down(values, left, heap_size, start, comparisons);
    }

    for (int end = heap_size - 1; end > 0; --end) {
        std::swap(values[left], values[left + end]);
        sift_down(values, left, end, 0, comparisons);
    }

    return comparisons;
}

static int depth_limit_for_size(std::size_t size) {
    int log2_floor = 0;
    while (size > 1) {
        size >>= 1U;
        ++log2_floor;
    }
    return 2 * log2_floor;
}

static u64 quicksort_introsort(std::vector<int>& values) {
    if (values.size() < 2) {
        return 0;
    }

    struct PendingRange {
        int left;
        int right;
        int depth_limit;
    };

    u64 comparisons = 0;
    std::vector<PendingRange> pending;
    pending.reserve(64);
    pending.push_back({0, static_cast<int>(values.size()) - 1, depth_limit_for_size(values.size())});

    while (!pending.empty()) {
        PendingRange current = pending.back();
        pending.pop_back();

        int left = current.left;
        int right = current.right;
        int depth_limit = current.depth_limit;

        while (left < right) {
            if (depth_limit == 0) {
                comparisons += heapsort_range(values, left, right);
                break;
            }

            --depth_limit;

            int pivot_index = left;
            comparisons += lomuto_partition(values, left, right, pivot_index);

            const int left_size = pivot_index - left;
            const int right_size = right - pivot_index;

            if (left_size < right_size) {
                if (right_size > 1) {
                    pending.push_back({pivot_index + 1, right, depth_limit});
                }
                right = pivot_index - 1;
            } else {
                if (left_size > 1) {
                    pending.push_back({left, pivot_index - 1, depth_limit});
                }
                left = pivot_index + 1;
            }
        }
    }

    return comparisons;
}

static void fill_random_permutation(std::vector<int>& values, SplitMix64& rng) {
    std::iota(values.begin(), values.end(), 0);

    for (int i = static_cast<int>(values.size()) - 1; i > 0; --i) {
        const int j = static_cast<int>(rng.bounded(static_cast<u32>(i + 1)));
        std::swap(values[i], values[j]);
    }
}

static void validate_real_quicksorts(u64 seed) {
    SplitMix64 rng(seed ^ 0x51a7ed5eed5eed5eULL);
    constexpr int n = 4096;

    std::vector<int> original(n);
    std::iota(original.begin(), original.end(), 0);
    for (int i = n - 1; i > 0; --i) {
        std::swap(original[i], original[static_cast<int>(rng.bounded(static_cast<u32>(i + 1)))]);
    }

    std::vector<int> fixed = original;
    std::vector<int> randomized = original;
    std::vector<int> introsort = original;
    SplitMix64 pivot_rng(seed ^ 0xd00df00d12345678ULL);

    (void)quicksort_original(fixed);
    (void)quicksort_randomized(randomized, pivot_rng);
    (void)quicksort_introsort(introsort);

    if (!std::is_sorted(fixed.begin(), fixed.end())) {
        throw std::runtime_error("Validation failed: original QuickSort did not sort the vector");
    }
    if (!std::is_sorted(randomized.begin(), randomized.end())) {
        throw std::runtime_error("Validation failed: randomized QuickSort did not sort the vector");
    }
    if (!std::is_sorted(introsort.begin(), introsort.end())) {
        throw std::runtime_error("Validation failed: Introsort did not sort the vector");
    }
}

static Aggregate summarize(const std::vector<u64>& values, u32 n, int exponent) {
    Aggregate agg;
    agg.n = n;
    agg.exponent = exponent;
    agg.runs = static_cast<int>(values.size());
    agg.min_value = *std::min_element(values.begin(), values.end());
    agg.max_value = *std::max_element(values.begin(), values.end());

    long double sum = 0.0L;
    for (u64 value : values) {
        sum += static_cast<long double>(value);
    }
    agg.mean = sum / static_cast<long double>(values.size());

    long double squared_error = 0.0L;
    for (u64 value : values) {
        const long double delta = static_cast<long double>(value) - agg.mean;
        squared_error += delta * delta;
    }
    agg.stddev = values.size() > 1
        ? std::sqrt(squared_error / static_cast<long double>(values.size() - 1))
        : 0.0L;

    const long double n_log_n = static_cast<long double>(n) * static_cast<long double>(exponent);
    agg.x_ratio = agg.mean / n_log_n;
    return agg;
}

static long double fit_x_least_squares(const std::vector<Aggregate>& rows) {
    long double numerator = 0.0L;
    long double denominator = 0.0L;

    for (const Aggregate& row : rows) {
        const long double basis = static_cast<long double>(row.n) * static_cast<long double>(row.exponent);
        numerator += row.mean * basis;
        denominator += basis * basis;
    }

    return numerator / denominator;
}

static long double harmonic_number(u32 n) {
    long double h = 0.0L;
    for (u32 i = 1; i <= n; ++i) {
        h += 1.0L / static_cast<long double>(i);
    }
    return h;
}

static long double expected_quicksort_comparisons(u32 n) {
    if (n < 2) {
        return 0.0L;
    }
    return 2.0L * static_cast<long double>(n + 1) * harmonic_number(n)
        - 4.0L * static_cast<long double>(n);
}

static void write_summary_csv(
    const std::filesystem::path& path,
    const std::vector<Aggregate>& original_rows,
    const std::vector<Aggregate>& improved_rows,
    const std::string& improved_algorithm
) {
    std::ofstream out(path);
    out << "algorithm,n,exponent,runs,mean_comparisons,stddev_comparisons,min_comparisons,"
        << "max_comparisons,x_ratio\n";

    auto write_rows = [&](const std::string& algorithm, const std::vector<Aggregate>& rows) {
        for (const Aggregate& row : rows) {
            out << algorithm << ','
                << row.n << ','
                << row.exponent << ','
                << row.runs << ','
                << std::fixed << std::setprecision(3) << static_cast<double>(row.mean) << ','
                << std::fixed << std::setprecision(3) << static_cast<double>(row.stddev) << ','
                << row.min_value << ','
                << row.max_value << ','
                << std::fixed << std::setprecision(6) << static_cast<double>(row.x_ratio)
                << '\n';
        }
    };

    write_rows("original_fixed_pivot", original_rows);
    write_rows(improved_algorithm, improved_rows);
}

static void write_runs_csv(
    const std::filesystem::path& path,
    const std::vector<std::vector<u64>>& original_run_values_by_size,
    const std::vector<std::vector<u64>>& improved_run_values_by_size,
    const std::string& improved_algorithm,
    int min_exp
) {
    std::ofstream out(path);
    out << "algorithm,n,exponent,run,comparisons,x_ratio\n";

    auto write_algorithm_runs = [&](const std::string& algorithm, const std::vector<std::vector<u64>>& rows) {
        for (std::size_t idx = 0; idx < rows.size(); ++idx) {
            const int exponent = min_exp + static_cast<int>(idx);
            const u32 n = 1U << exponent;
            const long double n_log_n = static_cast<long double>(n) * static_cast<long double>(exponent);

            for (std::size_t run = 0; run < rows[idx].size(); ++run) {
                const u64 comparisons = rows[idx][run];
                const long double x = static_cast<long double>(comparisons) / n_log_n;

                out << algorithm << ','
                    << n << ','
                    << exponent << ','
                    << (run + 1) << ','
                    << comparisons << ','
                    << std::fixed << std::setprecision(6) << static_cast<double>(x)
                    << '\n';
            }
        }
    };

    write_algorithm_runs("original_fixed_pivot", original_run_values_by_size);
    write_algorithm_runs(improved_algorithm, improved_run_values_by_size);
}

static void write_worst_case_reference_csv(const std::filesystem::path& path, int min_exp, int max_exp) {
    std::ofstream out(path);
    out << "n,exponent,original_sorted_worst_case,randomized_expected,original_x_ratio,randomized_x_ratio\n";

    for (int exponent = min_exp; exponent <= max_exp; ++exponent) {
        const u32 n = 1U << exponent;
        const long double n_log_n = static_cast<long double>(n) * static_cast<long double>(exponent);
        const long double original_worst = static_cast<long double>(n) * static_cast<long double>(n - 1) / 2.0L;
        const long double randomized_expected = expected_quicksort_comparisons(n);

        out << n << ','
            << exponent << ','
            << std::fixed << std::setprecision(3) << static_cast<double>(original_worst) << ','
            << std::fixed << std::setprecision(3) << static_cast<double>(randomized_expected) << ','
            << std::fixed << std::setprecision(6) << static_cast<double>(original_worst / n_log_n) << ','
            << std::fixed << std::setprecision(6) << static_cast<double>(randomized_expected / n_log_n)
            << '\n';
    }
}

static void write_adversarial_csv(const std::filesystem::path& path, int min_exp, int max_exp) {
    std::ofstream out(path);
    out << "input_order,n,exponent,original_fixed_pivot_comparisons,"
        << "introsort_deterministic_comparisons,original_x_ratio,introsort_x_ratio\n";

    for (const std::string input_order : {"sorted", "reversed"}) {
        for (int exponent = min_exp; exponent <= max_exp; ++exponent) {
            const u32 n = 1U << exponent;
            const long double n_log_n = static_cast<long double>(n) * static_cast<long double>(exponent);
            const u64 original_worst = static_cast<u64>(n) * static_cast<u64>(n - 1) / 2ULL;

            std::vector<int> values(n);
            if (input_order == "sorted") {
                std::iota(values.begin(), values.end(), 0);
            } else {
                for (u32 i = 0; i < n; ++i) {
                    values[i] = static_cast<int>(n - i - 1);
                }
            }

            const u64 introsort_comparisons = quicksort_introsort(values);
            if (!std::is_sorted(values.begin(), values.end())) {
                throw std::runtime_error("Introsort failed during adversarial experiment");
            }

            out << input_order << ','
                << n << ','
                << exponent << ','
                << original_worst << ','
                << introsort_comparisons << ','
                << std::fixed << std::setprecision(6) << static_cast<double>(static_cast<long double>(original_worst) / n_log_n) << ','
                << std::fixed << std::setprecision(6) << static_cast<double>(static_cast<long double>(introsort_comparisons) / n_log_n)
                << '\n';
        }
    }
}

static void write_report_notes(
    const std::filesystem::path& path,
    const std::vector<Aggregate>& original_rows,
    const std::vector<Aggregate>& improved_rows,
    const std::string& improved_algorithm
) {
    const long double x_original_fit = fit_x_least_squares(original_rows);
    const long double x_improved_fit = fit_x_least_squares(improved_rows);
    const Aggregate& last_original = original_rows.back();
    const Aggregate& last_improved = improved_rows.back();
    const bool using_introsort = improved_algorithm == "introsort_deterministic";

    std::ofstream out(path);
    out << "# Notas para o relatorio\n\n";
    out << "## Metodologia\n\n";
    out << "Foram avaliados vetores aleatorios de inteiros com elementos distintos, gerados como "
        << "permutacoes de `0` ate `n - 1`, e tamanhos de "
        << "`2^" << original_rows.front().exponent << "` ate `2^" << original_rows.back().exponent
        << "`. Para cada tamanho foram feitas " << original_rows.front().runs
        << " execucoes. Em cada execucao, a mesma permutacao foi copiada para as duas versoes do "
        << "QuickSort, e ambas foram ordenadas de fato. A contagem considera apenas comparacoes entre "
        << "elemento e pivo durante a particao.\n\n";

    out << "A versao original usa pivo fixo no ultimo elemento. ";
    if (using_introsort) {
        out << "A versao melhorada usa Introsort: ela comeca como QuickSort, mas troca para HeapSort "
            << "quando a profundidade das particoes passa de `2 floor(log2 n)`. Essa troca fornece "
            << "garantia deterministica de pior caso `O(n log n)`.\n\n";
    } else {
        out << "A nova versao, baseada no artigo de JaJa, usa pivo aleatorio. Em entradas aleatorias, "
            << "o pivo fixo do ultimo elemento ja possui rank uniformemente distribuido; por isso, "
            << "o caso medio das duas versoes tem a mesma distribuicao de comparacoes. A vantagem do "
            << "pivo aleatorio e remover a dependencia entre a escolha do pivo e uma entrada adversaria, "
            << "como um vetor ja ordenado.\n\n";
    }

    out << "## Valores empiricos de X\n\n";
    out << "- Ajuste por minimos quadrados para o original: `X = "
        << std::fixed << std::setprecision(6) << static_cast<double>(x_original_fit) << "`.\n";
    out << "- Ajuste por minimos quadrados para o melhorado: `X = "
        << std::fixed << std::setprecision(6) << static_cast<double>(x_improved_fit) << "`.\n";
    out << "- No maior tamanho (`n = " << last_original.n << "`), o original teve `X = "
        << std::fixed << std::setprecision(6) << static_cast<double>(last_original.x_ratio)
        << "` e media de `" << std::fixed << std::setprecision(3)
        << static_cast<double>(last_original.mean) << "` comparacoes.\n";
    out << "- No maior tamanho (`n = " << last_improved.n << "`), o melhorado teve `X = "
        << std::fixed << std::setprecision(6) << static_cast<double>(last_improved.x_ratio)
        << "` e media de `" << std::fixed << std::setprecision(3)
        << static_cast<double>(last_improved.mean) << "` comparacoes.\n\n";

    out << "O valor discutido em sala foi aproximadamente `1,4` para `n log2 n`. Os valores empiricos "
        << "ficam abaixo disso na faixa finita testada porque a formula completa do numero esperado de "
        << "comparacoes possui um termo linear negativo: `E[C_n] = 2(n + 1)H_n - 4n`. Como "
        << "`2 ln(n) = 2 ln(2) log2(n)`, o coeficiente assintotico tende a `2 ln(2) ~= 1,386`, "
        << "isto e, aproximadamente `1,4`.\n\n";

    out << "## Discussao da nova versao\n\n";
    if (using_introsort) {
        out << "O Introsort evita deterministicamente o pior caso quadratico porque limita a profundidade "
            << "da arvore de particoes e usa HeapSort nos subproblemas restantes. Assim, mesmo quando "
            << "o pivo fixo produzir particoes muito desbalanceadas, o custo total fica em `O(n log n)`. "
            << "No caso medio aleatorio, a diferenca tende a ser pequena, pois o fallback raramente e "
            << "necessario.\n";
    } else {
        out << "A nova versao nao melhora de forma relevante o caso medio quando as entradas ja sao aleatorias, "
            << "pois nesse cenario o pivo fixo tambem tem rank aleatorio. A melhora esta no comportamento "
            << "contra entradas adversarias: o QuickSort original com pivo fixo pode realizar "
            << "`n(n - 1)/2 = Theta(n^2)` comparacoes em vetor ordenado, enquanto o QuickSort randomizado "
            << "tem custo esperado `Theta(n log n)` e, conforme o artigo, `O(n log n)` com alta probabilidade "
            << "independentemente da distribuicao inicial da entrada.\n";
    }
}

int main(int argc, char** argv) {
    try {
        const Options opts = parse_args(argc, argv);
        validate_real_quicksorts(opts.seed);

        const std::filesystem::path out_dir(opts.out_dir);
        std::filesystem::create_directories(out_dir);
        const std::string improved_algorithm = opts.improved == "introsort"
            ? "introsort_deterministic"
            : "randomized_pivot";

        if (opts.adversary_only) {
            write_adversarial_csv(out_dir / "adversarial_comparisons.csv", opts.min_exp, opts.max_exp);
            std::cout << "Wrote " << (out_dir / "adversarial_comparisons.csv").string() << '\n';
            return 0;
        }

        std::vector<Aggregate> original_rows;
        std::vector<Aggregate> improved_rows;
        std::vector<std::vector<u64>> original_run_values_by_size;
        std::vector<std::vector<u64>> improved_run_values_by_size;

        SplitMix64 vector_rng(opts.seed);
        SplitMix64 pivot_rng(opts.seed ^ 0xd00df00d12345678ULL);

        for (int exponent = opts.min_exp; exponent <= opts.max_exp; ++exponent) {
            const u32 n = 1U << exponent;
            std::vector<int> input(n);
            std::vector<int> original;
            std::vector<int> improved;
            original.reserve(n);
            improved.reserve(n);

            std::vector<u64> original_values;
            std::vector<u64> improved_values;
            original_values.reserve(static_cast<std::size_t>(opts.runs));
            improved_values.reserve(static_cast<std::size_t>(opts.runs));

            for (int run = 0; run < opts.runs; ++run) {
                fill_random_permutation(input, vector_rng);

                original = input;
                improved = input;

                const u64 original_comparisons = quicksort_original(original);
                const u64 improved_comparisons = opts.improved == "introsort"
                    ? quicksort_introsort(improved)
                    : quicksort_randomized(improved, pivot_rng);

                if (run == 0) {
                    if (!std::is_sorted(original.begin(), original.end())) {
                        throw std::runtime_error("Original QuickSort failed during experiment");
                    }
                    if (!std::is_sorted(improved.begin(), improved.end())) {
                        throw std::runtime_error("Improved QuickSort failed during experiment");
                    }
                }

                original_values.push_back(original_comparisons);
                improved_values.push_back(improved_comparisons);
            }

            Aggregate original_row = summarize(original_values, n, exponent);
            Aggregate improved_row = summarize(improved_values, n, exponent);
            original_rows.push_back(original_row);
            improved_rows.push_back(improved_row);
            original_run_values_by_size.push_back(std::move(original_values));
            improved_run_values_by_size.push_back(std::move(improved_values));

            std::cout << "n=2^" << exponent
                      << " original_mean=" << std::fixed << std::setprecision(2) << static_cast<double>(original_row.mean)
                      << " original_X=" << std::fixed << std::setprecision(6) << static_cast<double>(original_row.x_ratio)
                      << " improved_mean=" << std::fixed << std::setprecision(2) << static_cast<double>(improved_row.mean)
                      << " improved_X=" << std::fixed << std::setprecision(6) << static_cast<double>(improved_row.x_ratio)
                      << '\n';
        }

        write_summary_csv(out_dir / "comparisons_summary.csv", original_rows, improved_rows, improved_algorithm);
        write_runs_csv(out_dir / "comparisons_runs.csv", original_run_values_by_size, improved_run_values_by_size, improved_algorithm, opts.min_exp);
        write_worst_case_reference_csv(out_dir / "worst_case_reference.csv", opts.min_exp, opts.max_exp);
        write_adversarial_csv(out_dir / "adversarial_comparisons.csv", opts.min_exp, opts.max_exp);
        write_report_notes(out_dir / "report_notes.md", original_rows, improved_rows, improved_algorithm);

        std::cout << "Wrote " << (out_dir / "comparisons_summary.csv").string() << '\n';
        std::cout << "Wrote " << (out_dir / "comparisons_runs.csv").string() << '\n';
        std::cout << "Wrote " << (out_dir / "worst_case_reference.csv").string() << '\n';
        std::cout << "Wrote " << (out_dir / "adversarial_comparisons.csv").string() << '\n';
        std::cout << "Wrote " << (out_dir / "report_notes.md").string() << '\n';
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << '\n';
        print_usage(argv[0]);
        return 1;
    }

    return 0;
}
