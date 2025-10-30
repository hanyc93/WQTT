import re
import os
import statistics

# === SETTINGS ===
expected_count = 100
clients = range(1, 11)
intervals = [60000, 30000, 5000]  # for scenario 1
scenarios = [1, 2, 3, 4]
folder = "."
summary_file = "results_summary.txt"

# === BEGIN ===
results = []


def add_group_average(results, group_name, group_stats):
    """Add average line for a group of clients."""
    if not group_stats:
        return
    fp = sum(s["fp"] for s in group_stats) / len(group_stats)
    fn = sum(s["fn"] for s in group_stats) / len(group_stats)
    tp = sum(s["tp"] for s in group_stats) / len(group_stats)
    acc = sum(s["acc"] for s in group_stats) / len(group_stats)
    pdr = sum(s["pdr"] for s in group_stats) / len(group_stats)

    rtt_min = [s["min_rtt"] for s in group_stats if s["min_rtt"] is not None]
    rtt_avg = [s["avg_rtt"] for s in group_stats if s["avg_rtt"] is not None]
    rtt_max = [s["max_rtt"] for s in group_stats if s["max_rtt"] is not None]

    min_rtt = int(statistics.mean(rtt_min)) if rtt_min else "-"
    avg_rtt = statistics.mean(rtt_avg) if rtt_avg else "-"
    max_rtt = int(statistics.mean(rtt_max)) if rtt_max else "-"

    results.append(
        f"{group_name:<10}{fp:>6.0f}{fn:>6.0f}{tp:>8.0f}"
        f"{acc:>10.2f}{pdr:>10.2f}{min_rtt:>10}{avg_rtt:>10.2f}{max_rtt:>10}\n"
    )


def process_file(filename, subscribed_topics):
    """Process a single client log file."""
    pattern_from = r"\[From WQTT broker\] PUB:topic(\d+):Hello from client (\d+) msg (\d+)"
    pattern_elapsed = r"Elapsed:(\d+)"
    total_received_pairs = set()
    fp_pairs = set()
    received_msgs = {}
    elapsed_values = []
    ignore_until = -1

    with open(filename, "r", encoding="utf-8") as f:
        lines = [line.strip() for line in f]

    for i, line in enumerate(lines):
        if "[From WQTT broker] SUBACK" in line:
            ignore_until = i + 10
            continue

        m = re.search(pattern_from, line)
        if m:
            topic_num = int(m.group(1))
            msg_num = int(m.group(3))
            if 1 <= msg_num <= expected_count:
                pair = (topic_num, msg_num)
                if pair not in total_received_pairs:
                    total_received_pairs.add(pair)
                    received_msgs.setdefault(topic_num, []).append(msg_num)
                    if topic_num not in subscribed_topics:
                        fp_pairs.add(pair)

        m2 = re.search(pattern_elapsed, line)
        if m2 and i > ignore_until:
            elapsed_values.append(int(m2.group(1)))

    fp = len(fp_pairs)
    tp = len(total_received_pairs) - fp
    fn = sum(expected_count - len(received_msgs.get(t, [])) for t in subscribed_topics)
    denom_acc = tp + fp + fn
    denom_pdr = tp + fn
    acc = (tp / denom_acc * 100) if denom_acc else 0.0
    pdr = (tp / denom_pdr * 100) if denom_pdr else 0.0

    if elapsed_values:
        min_rtt = min(elapsed_values)
        avg_rtt = sum(elapsed_values) / len(elapsed_values)
        max_rtt = max(elapsed_values)
    else:
        min_rtt = avg_rtt = max_rtt = None

    return {
        "fp": fp,
        "fn": fn,
        "tp": tp,
        "acc": acc,
        "pdr": pdr,
        "min_rtt": min_rtt,
        "avg_rtt": avg_rtt,
        "max_rtt": max_rtt,
    }


# === MAIN LOOP ===
for scenario in scenarios:
    results.append(f"\n\n==================== Scenario {scenario} ====================\n")

    # --- Scenario 1 (with intervals) ---
    if scenario == 1:
        for interval in intervals:
            results.append(f"\n===== Interval {interval} ms =====\n")
            results.append(
                f"{'Client':<10}{'FP':>6}{'FN':>6}{'TP':>8}"
                f"{'A (%)':>10}{'PDR (%)':>10}{'MinRTT':>10}"
                f"{'AvgRTT':>10}{'MaxRTT':>10}\n"
            )
            results.append("-" * 90 + "\n")

            group1, group2, all_clients = [], [], []

            for client in clients:
                filename = os.path.join(folder, f"client{client}_scenario{scenario}_{interval}ms.txt")
                if not os.path.exists(filename):
                    results.append(f"[SKIP] {filename} not found\n")
                    continue

                subscribed_topics = set(range(1, 6)) if client <= 5 else set(range(6, 11))
                stats = process_file(filename, subscribed_topics)

                if stats["avg_rtt"] is not None:
                    results.append(
                        f"{client:<10}{stats['fp']:>6}{stats['fn']:>6}{stats['tp']:>8}"
                        f"{stats['acc']:>10.2f}{stats['pdr']:>10.2f}"
                        f"{stats['min_rtt']:>10}{stats['avg_rtt']:>10.2f}{stats['max_rtt']:>10}\n"
                    )
                else:
                    results.append(
                        f"{client:<10}{stats['fp']:>6}{stats['fn']:>6}{stats['tp']:>8}"
                        f"{stats['acc']:>10.2f}{stats['pdr']:>10.2f}"
                        f"{'-':>10}{'-':>10}{'-':>10}\n"
                    )

                all_clients.append(stats)
                (group1 if client <= 5 else group2).append(stats)

            results.append("-" * 90 + "\n")
            add_group_average(results, "Avg 1-5", group1)
            add_group_average(results, "Avg 6-10", group2)
            add_group_average(results, "Avg 1-10", all_clients)
            results.append("\n" + "-" * 90 + "\n")

    # --- Scenario 2–4 (no intervals) ---
    else:
        results.append(
            f"\n{'Client':<10}{'FP':>6}{'FN':>6}{'TP':>8}"
            f"{'A (%)':>10}{'PDR (%)':>10}{'MinRTT':>10}"
            f"{'AvgRTT':>10}{'MaxRTT':>10}\n"
        )
        results.append("-" * 90 + "\n")

        group1, group2, all_clients = [], [], []

        for client in clients:
            filename = os.path.join(folder, f"client{client}_scenario{scenario}.txt")
            if not os.path.exists(filename):
                results.append(f"[SKIP] {filename} not found\n")
                continue

            subscribed_topics = set(range(1, 6)) if client <= 5 else set(range(6, 11))
            stats = process_file(filename, subscribed_topics)

            if stats["avg_rtt"] is not None:
                results.append(
                    f"{client:<10}{stats['fp']:>6}{stats['fn']:>6}{stats['tp']:>8}"
                    f"{stats['acc']:>10.2f}{stats['pdr']:>10.2f}"
                    f"{stats['min_rtt']:>10}{stats['avg_rtt']:>10.2f}{stats['max_rtt']:>10}\n"
                )
            else:
                results.append(
                    f"{client:<10}{stats['fp']:>6}{stats['fn']:>6}{stats['tp']:>8}"
                    f"{stats['acc']:>10.2f}{stats['pdr']:>10.2f}"
                    f"{'-':>10}{'-':>10}{'-':>10}\n"
                )

            all_clients.append(stats)
            (group1 if client <= 5 else group2).append(stats)

        results.append("-" * 90 + "\n")
        add_group_average(results, "Avg 1-5", group1)
        add_group_average(results, "Avg 6-10", group2)
        add_group_average(results, "Avg 1-10", all_clients)
        results.append("\n" + "-" * 90 + "\n")

# === WRITE FILE ===
with open(summary_file, "w", encoding="utf-8") as f:
    f.writelines(results)

print(f"✅ Results saved to '{summary_file}'")
