from __future__ import annotations

import argparse
import csv
import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


WIDTH = 1800
HEIGHT = 1100
MARGIN_LEFT = 165
MARGIN_RIGHT = 80
MARGIN_TOP = 150
MARGIN_BOTTOM = 165

COLORS = {
    "original": (37, 99, 235),
    "randomized": (220, 38, 38),
    "reference": (15, 118, 110),
    "grid": (226, 232, 240),
    "axis": (30, 41, 59),
    "text": (15, 23, 42),
    "muted": (71, 85, 105),
    "background": (255, 255, 255),
}


def load_font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    candidates = [
        Path("C:/Windows/Fonts/arialbd.ttf" if bold else "C:/Windows/Fonts/arial.ttf"),
        Path("C:/Windows/Fonts/segoeuib.ttf" if bold else "C:/Windows/Fonts/segoeui.ttf"),
    ]
    for candidate in candidates:
        if candidate.exists():
            return ImageFont.truetype(str(candidate), size=size)
    return ImageFont.load_default()


FONT_TITLE = load_font(42, True)
FONT_SUBTITLE = load_font(25)
FONT_LABEL = load_font(23)
FONT_SMALL = load_font(20)
FONT_LEGEND = load_font(22)


def read_summary(path: Path) -> list[dict[str, str]]:
    with path.open(newline="", encoding="utf-8") as file:
        return list(csv.DictReader(file))


def read_worst_case(path: Path) -> list[dict[str, str]]:
    with path.open(newline="", encoding="utf-8") as file:
        return list(csv.DictReader(file))


def read_adversarial(path: Path) -> list[dict[str, str]]:
    with path.open(newline="", encoding="utf-8") as file:
        return list(csv.DictReader(file))


def fmt_millions(value: float) -> str:
    if value >= 1_000_000:
        return f"{value / 1_000_000:.0f}M"
    if value >= 1_000:
        return f"{value / 1_000:.0f}k"
    return f"{value:.0f}"


def fmt_power(exponent: int) -> str:
    return f"2^{exponent}"


def nice_ticks(max_value: float, count: int = 6) -> list[float]:
    if max_value <= 0:
        return [0.0]
    raw_step = max_value / (count - 1)
    magnitude = 10 ** math.floor(math.log10(raw_step))
    fraction = raw_step / magnitude
    if fraction <= 1:
        nice_fraction = 1
    elif fraction <= 2:
        nice_fraction = 2
    elif fraction <= 5:
        nice_fraction = 5
    else:
        nice_fraction = 10
    step = nice_fraction * magnitude
    top = math.ceil(max_value / step) * step
    return [i * step for i in range(int(top / step) + 1)]


def draw_base(title: str, subtitle: str, y_label: str) -> tuple[Image.Image, ImageDraw.ImageDraw]:
    image = Image.new("RGB", (WIDTH, HEIGHT), COLORS["background"])
    draw = ImageDraw.Draw(image)

    draw.text((MARGIN_LEFT, 45), title, fill=COLORS["text"], font=FONT_TITLE)
    draw.text((MARGIN_LEFT, 98), subtitle, fill=COLORS["muted"], font=FONT_SUBTITLE)

    plot_left = MARGIN_LEFT
    plot_top = MARGIN_TOP
    plot_right = WIDTH - MARGIN_RIGHT
    plot_bottom = HEIGHT - MARGIN_BOTTOM

    draw.line((plot_left, plot_bottom, plot_right, plot_bottom), fill=COLORS["axis"], width=3)
    draw.line((plot_left, plot_top, plot_left, plot_bottom), fill=COLORS["axis"], width=3)

    label_image = Image.new("RGBA", (420, 60), (255, 255, 255, 0))
    label_draw = ImageDraw.Draw(label_image)
    label_draw.text((0, 0), y_label, fill=COLORS["axis"], font=FONT_LABEL)
    rotated = label_image.rotate(90, expand=True)
    image.paste(rotated, (32, int((HEIGHT - rotated.height) / 2)), rotated)

    draw.text((int((plot_left + plot_right) / 2) - 170, HEIGHT - 78), "Tamanho do vetor (n)", fill=COLORS["axis"], font=FONT_LABEL)
    return image, draw


def plot_linear(
    rows: list[dict[str, str]],
    out_path: Path,
    title: str,
    subtitle: str,
    y_label: str,
    value_column: str,
    reference_y: float | None = None,
    reference_label: str | None = None,
    y_min: float | None = None,
    y_max: float | None = None,
) -> None:
    image, draw = draw_base(title, subtitle, y_label)
    plot_left = MARGIN_LEFT
    plot_top = MARGIN_TOP
    plot_right = WIDTH - MARGIN_RIGHT
    plot_bottom = HEIGHT - MARGIN_BOTTOM

    grouped: dict[str, list[tuple[int, float]]] = {}
    for row in rows:
        algorithm = row["algorithm"]
        grouped.setdefault(algorithm, []).append((int(row["exponent"]), float(row[value_column])))

    exponents = sorted({exponent for values in grouped.values() for exponent, _ in values})
    min_exp = min(exponents)
    max_exp = max(exponents)

    all_values = [value for values in grouped.values() for _, value in values]
    bottom_value = min(all_values) if y_min is None else y_min
    top_value = max(all_values) if y_max is None else y_max
    if reference_y is not None:
        bottom_value = min(bottom_value, reference_y)
        top_value = max(top_value, reference_y)

    if y_min is None:
        bottom_value = 0.0 if bottom_value >= 0 else bottom_value
    if y_max is None:
        top_value *= 1.08

    if value_column == "x_ratio":
        ticks = [round(y_min + i * (y_max - y_min) / 5, 2) for i in range(6)] if y_min is not None and y_max is not None else []
    else:
        ticks = nice_ticks(top_value)

    def x_pos(exponent: int) -> int:
        if max_exp == min_exp:
            return int((plot_left + plot_right) / 2)
        return int(plot_left + (exponent - min_exp) / (max_exp - min_exp) * (plot_right - plot_left))

    def y_pos(value: float) -> int:
        return int(plot_bottom - (value - bottom_value) / (top_value - bottom_value) * (plot_bottom - plot_top))

    for tick in ticks:
        y = y_pos(tick)
        draw.line((plot_left, y, plot_right, y), fill=COLORS["grid"], width=2)
        label = f"{tick:.2f}" if value_column == "x_ratio" else fmt_millions(tick)
        draw.text((plot_left - 95, y - 13), label, fill=COLORS["muted"], font=FONT_SMALL)

    for exponent in exponents:
        x = x_pos(exponent)
        draw.line((x, plot_bottom, x, plot_bottom + 9), fill=COLORS["axis"], width=2)
        draw.text((x - 22, plot_bottom + 24), fmt_power(exponent), fill=COLORS["muted"], font=FONT_SMALL)

    if reference_y is not None:
        y = y_pos(reference_y)
        for x in range(plot_left, plot_right, 24):
            draw.line((x, y, min(x + 13, plot_right), y), fill=COLORS["reference"], width=3)
        if reference_label:
            draw.text((plot_right - 235, y - 35), reference_label, fill=COLORS["reference"], font=FONT_LEGEND)

    line_specs = {
        "original_fixed_pivot": ("Original: pivo fixo", COLORS["original"], "circle"),
        "randomized_pivot": ("Randomizado: pivo aleatorio", COLORS["randomized"], "square"),
        "introsort_deterministic": ("Introsort: garantia deterministica", COLORS["randomized"], "square"),
    }

    for algorithm, values in grouped.items():
        label, color, marker = line_specs.get(algorithm, (algorithm, COLORS["randomized"], "square"))
        points = [(x_pos(exp), y_pos(value)) for exp, value in sorted(values)]
        if len(points) > 1:
            if algorithm == "randomized_pivot":
                for start, end in zip(points, points[1:]):
                    x1, y1 = start
                    x2, y2 = end
                    segments = 28
                    for i in range(0, segments, 2):
                        xa = int(x1 + (x2 - x1) * i / segments)
                        ya = int(y1 + (y2 - y1) * i / segments)
                        xb = int(x1 + (x2 - x1) * (i + 1) / segments)
                        yb = int(y1 + (y2 - y1) * (i + 1) / segments)
                        draw.line((xa, ya, xb, yb), fill=color, width=4)
            else:
                draw.line(points, fill=color, width=4)

        for x, y in points:
            if marker == "circle":
                draw.ellipse((x - 7, y - 7, x + 7, y + 7), fill=color)
            else:
                draw.rectangle((x - 7, y - 7, x + 7, y + 7), fill=color)

    legend_x = MARGIN_LEFT
    legend_y = HEIGHT - 123
    legend_keys = [key for key in ["original_fixed_pivot", "randomized_pivot", "introsort_deterministic"] if key in grouped]
    for index, key in enumerate(legend_keys):
        label, color, marker = line_specs.get(key, (key, COLORS["randomized"], "square"))
        x = legend_x + index * 390
        y = legend_y
        if marker == "circle":
            draw.ellipse((x, y + 4, x + 18, y + 22), fill=color)
        else:
            draw.rectangle((x, y + 4, x + 18, y + 22), fill=color)
        draw.text((x + 30, y), label, fill=COLORS["text"], font=FONT_LEGEND)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    image.save(out_path, quality=95)


def plot_worst_case(rows: list[dict[str, str]], out_path: Path) -> None:
    image, draw = draw_base(
        "Pior caso do pivo fixo vs QuickSort randomizado",
        "Entrada ordenada no original cresce quadraticamente; randomizado preserva expectativa n log n.",
        "Comparacoes (escala log10)",
    )
    plot_left = MARGIN_LEFT
    plot_top = MARGIN_TOP
    plot_right = WIDTH - MARGIN_RIGHT
    plot_bottom = HEIGHT - MARGIN_BOTTOM

    data = [
        (
            int(row["exponent"]),
            float(row["original_sorted_worst_case"]),
            float(row["randomized_expected"]),
        )
        for row in rows
    ]
    min_exp = min(item[0] for item in data)
    max_exp = max(item[0] for item in data)

    all_values = [value for _, original, randomized in data for value in (original, randomized)]
    min_log = math.floor(math.log10(min(all_values)))
    max_log = math.ceil(math.log10(max(all_values)))

    def x_pos(exponent: int) -> int:
        return int(plot_left + (exponent - min_exp) / (max_exp - min_exp) * (plot_right - plot_left))

    def y_pos(value: float) -> int:
        log_value = math.log10(value)
        return int(plot_bottom - (log_value - min_log) / (max_log - min_log) * (plot_bottom - plot_top))

    for power in range(min_log, max_log + 1):
        value = 10 ** power
        y = y_pos(value)
        draw.line((plot_left, y, plot_right, y), fill=COLORS["grid"], width=2)
        draw.text((plot_left - 105, y - 13), f"1e{power}", fill=COLORS["muted"], font=FONT_SMALL)

    for exponent, _, _ in data:
        x = x_pos(exponent)
        draw.line((x, plot_bottom, x, plot_bottom + 9), fill=COLORS["axis"], width=2)
        draw.text((x - 22, plot_bottom + 24), fmt_power(exponent), fill=COLORS["muted"], font=FONT_SMALL)

    original_points = [(x_pos(exp), y_pos(original)) for exp, original, _ in data]
    randomized_points = [(x_pos(exp), y_pos(randomized)) for exp, _, randomized in data]

    draw.line(original_points, fill=COLORS["original"], width=4)
    draw.line(randomized_points, fill=COLORS["randomized"], width=4)

    for x, y in original_points:
        draw.ellipse((x - 7, y - 7, x + 7, y + 7), fill=COLORS["original"])
    for x, y in randomized_points:
        draw.rectangle((x - 7, y - 7, x + 7, y + 7), fill=COLORS["randomized"])

    legend_y = HEIGHT - 123
    draw.ellipse((MARGIN_LEFT, legend_y + 4, MARGIN_LEFT + 18, legend_y + 22), fill=COLORS["original"])
    draw.text((MARGIN_LEFT + 30, legend_y), "Original em vetor ordenado", fill=COLORS["text"], font=FONT_LEGEND)
    x2 = MARGIN_LEFT + 440
    draw.rectangle((x2, legend_y + 4, x2 + 18, legend_y + 22), fill=COLORS["randomized"])
    draw.text((x2 + 30, legend_y), "Randomizado esperado", fill=COLORS["text"], font=FONT_LEGEND)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    image.save(out_path, quality=95)


def plot_adversarial(rows: list[dict[str, str]], out_path: Path) -> None:
    image, draw = draw_base(
        "Teste adversario: vetor ordenado e reverso",
        "Original com pivo fixo cresce quadraticamente; Introsort limita o pior caso.",
        "Comparacoes (escala log10)",
    )
    plot_left = MARGIN_LEFT
    plot_top = MARGIN_TOP
    plot_right = WIDTH - MARGIN_RIGHT
    plot_bottom = HEIGHT - MARGIN_BOTTOM

    by_order: dict[str, list[dict[str, str]]] = {"sorted": [], "reversed": []}
    for row in rows:
        by_order[row["input_order"]].append(row)

    exponents = sorted({int(row["exponent"]) for row in rows})
    min_exp = min(exponents)
    max_exp = max(exponents)

    all_values = []
    for row in rows:
        all_values.append(float(row["original_fixed_pivot_comparisons"]))
        all_values.append(float(row["introsort_deterministic_comparisons"]))
    min_log = math.floor(math.log10(min(all_values)))
    max_log = math.ceil(math.log10(max(all_values)))

    def x_pos(exponent: int) -> int:
        return int(plot_left + (exponent - min_exp) / (max_exp - min_exp) * (plot_right - plot_left))

    def y_pos(value: float) -> int:
        log_value = math.log10(value)
        return int(plot_bottom - (log_value - min_log) / (max_log - min_log) * (plot_bottom - plot_top))

    for power in range(min_log, max_log + 1):
        value = 10 ** power
        y = y_pos(value)
        draw.line((plot_left, y, plot_right, y), fill=COLORS["grid"], width=2)
        draw.text((plot_left - 105, y - 13), f"1e{power}", fill=COLORS["muted"], font=FONT_SMALL)

    for exponent in exponents:
        x = x_pos(exponent)
        draw.line((x, plot_bottom, x, plot_bottom + 9), fill=COLORS["axis"], width=2)
        draw.text((x - 22, plot_bottom + 24), fmt_power(exponent), fill=COLORS["muted"], font=FONT_SMALL)

    sorted_rows = sorted(by_order["sorted"], key=lambda row: int(row["exponent"]))
    reversed_rows = sorted(by_order["reversed"], key=lambda row: int(row["exponent"]))

    original_points = [
        (x_pos(int(row["exponent"])), y_pos(float(row["original_fixed_pivot_comparisons"])))
        for row in sorted_rows
    ]
    introsort_sorted_points = [
        (x_pos(int(row["exponent"])), y_pos(float(row["introsort_deterministic_comparisons"])))
        for row in sorted_rows
    ]
    introsort_reversed_points = [
        (x_pos(int(row["exponent"])), y_pos(float(row["introsort_deterministic_comparisons"])))
        for row in reversed_rows
    ]

    draw.line(original_points, fill=COLORS["original"], width=4)
    draw.line(introsort_sorted_points, fill=COLORS["randomized"], width=4)

    for start, end in zip(introsort_reversed_points, introsort_reversed_points[1:]):
        x1, y1 = start
        x2, y2 = end
        segments = 28
        for i in range(0, segments, 2):
            xa = int(x1 + (x2 - x1) * i / segments)
            ya = int(y1 + (y2 - y1) * i / segments)
            xb = int(x1 + (x2 - x1) * (i + 1) / segments)
            yb = int(y1 + (y2 - y1) * (i + 1) / segments)
            draw.line((xa, ya, xb, yb), fill=COLORS["reference"], width=4)

    for x, y in original_points:
        draw.ellipse((x - 7, y - 7, x + 7, y + 7), fill=COLORS["original"])
    for x, y in introsort_sorted_points:
        draw.rectangle((x - 7, y - 7, x + 7, y + 7), fill=COLORS["randomized"])
    for x, y in introsort_reversed_points:
        draw.polygon([(x, y - 9), (x - 8, y + 7), (x + 8, y + 7)], fill=COLORS["reference"])

    legend_y = HEIGHT - 123
    x = MARGIN_LEFT
    draw.ellipse((x, legend_y + 4, x + 18, legend_y + 22), fill=COLORS["original"])
    draw.text((x + 30, legend_y), "Original: ordenado/reverso", fill=COLORS["text"], font=FONT_LEGEND)
    x += 430
    draw.rectangle((x, legend_y + 4, x + 18, legend_y + 22), fill=COLORS["randomized"])
    draw.text((x + 30, legend_y), "Introsort: ordenado", fill=COLORS["text"], font=FONT_LEGEND)
    x += 355
    draw.polygon([(x + 9, legend_y + 3), (x, legend_y + 22), (x + 18, legend_y + 22)], fill=COLORS["reference"])
    draw.text((x + 30, legend_y), "Introsort: reverso", fill=COLORS["text"], font=FONT_LEGEND)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    image.save(out_path, quality=95)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--data-dir", default="data")
    parser.add_argument("--out-dir", default="charts")
    args = parser.parse_args()

    data_dir = Path(args.data_dir)
    out_dir = Path(args.out_dir)

    summary_rows = read_summary(data_dir / "comparisons_summary.csv")
    worst_rows = read_worst_case(data_dir / "worst_case_reference.csv")
    adversarial_path = data_dir / "adversarial_comparisons.csv"
    adversarial_rows = read_adversarial(adversarial_path) if adversarial_path.exists() else []

    plot_linear(
        summary_rows,
        out_dir / "media_comparacoes.png",
        "Media de comparacoes do QuickSort",
        "1000 execucoes para cada tamanho, de 2^10 a 2^20.",
        "Media de comparacoes",
        "mean_comparisons",
    )

    plot_linear(
        summary_rows,
        out_dir / "comparativo_media_original_introsort.png",
        "Comparativo da media de comparacoes",
        "QuickSort original com pivo fixo vs Introsort, 1000 execucoes por tamanho.",
        "Media de comparacoes",
        "mean_comparisons",
    )

    plot_linear(
        summary_rows,
        out_dir / "x_empirico.png",
        "Coeficiente empirico X em X n log2 n",
        "O coeficiente cresce lentamente em direcao ao valor assintotico discutido em sala.",
        "X = comparacoes / (n log2 n)",
        "x_ratio",
        reference_y=2 * math.log(2),
        reference_label="2 ln(2) ~= 1,386",
        y_min=1.05,
        y_max=1.42,
    )

    plot_linear(
        summary_rows,
        out_dir / "comparativo_x_original_introsort.png",
        "Comparativo do coeficiente empirico X",
        "X = media de comparacoes / (n log2 n), para original e Introsort.",
        "X = comparacoes / (n log2 n)",
        "x_ratio",
        reference_y=2 * math.log(2),
        reference_label="2 ln(2) ~= 1,386",
        y_min=1.05,
        y_max=1.42,
    )

    plot_worst_case(worst_rows, out_dir / "pior_caso_vs_randomizado.png")

    if adversarial_rows:
        plot_adversarial(adversarial_rows, out_dir / "pior_caso_original_introsort.png")

    print(f"Wrote {out_dir / 'media_comparacoes.png'}")
    print(f"Wrote {out_dir / 'comparativo_media_original_introsort.png'}")
    print(f"Wrote {out_dir / 'x_empirico.png'}")
    print(f"Wrote {out_dir / 'comparativo_x_original_introsort.png'}")
    print(f"Wrote {out_dir / 'pior_caso_vs_randomizado.png'}")
    if adversarial_rows:
        print(f"Wrote {out_dir / 'pior_caso_original_introsort.png'}")


if __name__ == "__main__":
    main()
