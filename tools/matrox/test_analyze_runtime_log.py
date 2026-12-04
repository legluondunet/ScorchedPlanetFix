#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Synthetic test cases only: no game content or user's real logs in repo."""
import importlib.util
import contextlib
import io
import tempfile
import unittest
from pathlib import Path

SOURCE = Path(__file__).with_name("analyze_runtime_log.py")
spec = importlib.util.spec_from_file_location("analyze_runtime_log", SOURCE)
analyzer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(analyzer)

class RuntimeLogTests(unittest.TestCase):
    def parse(self, body):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory, "ScorchedPlanetFix.log")
            path.write_text(body, encoding="utf-8")
            return analyzer.parse_log(path)

    GPU_SESSION = """msiInit width=640
PREVIEW_RENDERER requested=vulkan (experimental)
PREVIEW_RENDERER active=vulkan (CPU raster)
GPU_SHADOW_AUTO enabled sample=1/120 max_passes=1
GPU_BYPASS pilot max_triangles=1
GPU_CPU_REPLAY PASS frame=120 draws=8 exact=256000 mask_diff=0 written=100
GPU_SHADOW PASS frame=120 draws=8 active=90 exact=88 one_lsb=1 edge=1 unexplained=0 outside_bounds=0 scope=auto
GPU_TAGGED_BATCH PASS frame=120 draws=8 written=99 untouched=255901 color_diff=0 coverage_diff=0 invalid=0 homogeneous=1 provenance_checked=99 provenance_diff=0
GPU_RETIREMENT PASS frame=120 draws=8 gpu_tested=1 gpu_written=99 cpu_written=100 errors=0
GPU_COVERAGE PASS frame=120 cpu_written=100 gpu_written=99 unexplained=0 outside=0 invalid=0
GPU_BYPASS OK frame=240 written=5
GPU_BYPASS changed= 4 elapsed_ms= 1
GPU_DEFER_AUDIT eligible= 10 mapped= 2
GPU_DEFER_AUDIT invalidated= 8 unknown= 0
GPU_DEFER_AUDIT groups= 2 group_draws= 8
GPU_DEFER_AUDIT multi_groups= 2 multi_draws= 8
GPU_DEFER_AUDIT max_group= 4 counts_ok= 1
GPU_DEFER_STRICT eligible= 9 mapped= 2
GPU_DEFER_STRICT invalidated= 7 unknown= 0
GPU_DEFER_STRICT groups= 3 group_draws= 7
GPU_DEFER_STRICT multi_groups= 2 multi_draws= 6
GPU_DEFER_STRICT max_group= 3 counts_ok= 1
GPU_DUAL_VIEW mapped=1 guard=0
GPU_DUAL_VIEW checks= 4 mismatch= 0
GPU_DUAL_VIEW thread_checks= 55 foreign= 0
GPU_DUAL_VIEW_RELEASE success= 1
GPU_SHADOW_AUTO sampled= 2 empty= 1
GPU_SHADOW_AUTO passed= 1 differences= 0
GPU_SHADOW_AUTO errors= 0 skipped= 0
GPU_SHADOW_AUTO disabled= 0 counts_ok= 1
GPU_BYPASS sampled_frames= 1 empty= 0
GPU_BYPASS attempted= 1 passed= 1
GPU_BYPASS failed= 0 disabled= 0
GPU_BYPASS written= 5 changed= 4
SESSION_VULKAN frames= 300 skipped= 0
SESSION_VULKAN present_ms= 2 recreates= 0
msiExit total_frames= 300 triangles= 1200
MSI_HEAP_TRACKER exit_live= 0 peak_live= 5
SHUTDOWN_COMPLETE elapsed_ms= 2
"""
    def test_gpu_full_diagnostic_gate(self):
        r = self.parse(self.GPU_SESSION)["gpu_diagnostics"]
        self.assertEqual(r["status"], "validated", r)
        self.assertEqual(r["totals"]["GPU_CPU_REPLAY"]["exact_pixels"], 256000)
        self.assertEqual(r["totals"]["GPU_RETIREMENT"]["gpu_tested"], 1)

    def test_gpu_gate_rejects_contradictory_and_missing_evidence(self):
        for before, after, expected in (
            ("mask_diff=0", "mask_diff=1", "failed"),
            ("cpu_written=100 errors=0", "cpu_written=101 errors=0", "failed"),
            ("GPU_RETIREMENT PASS", "GPU_RETIREMENT ERROR", "failed"),
            ("GPU_DUAL_VIEW_RELEASE success= 1", "", "incomplete"),
            ("foreign= 0", "foreign= 1", "incomplete"),
            ("max_passes=1", "max_passes=24", "incomplete"),
            ("GPU_DUAL_VIEW mapped=1", "GPU_DUAL_VIEW mapped=0", "incomplete"),
            ("GROUP_NOT_PRESENT", "GROUP_NOT_PRESENT", "validated"),
        ):
            with self.subTest(before=before):
                r = self.parse(self.GPU_SESSION.replace(before, after))["gpu_diagnostics"]
                self.assertEqual(r["status"], expected, r)

    def test_gpu_roi_gate(self):
        line = "GPU_TAGGED_ROI PASS frame=120 draws=8 exact=256000 bytes=23760 full_bytes=1024000\n"
        single = "GPU_BYPASS_ROI PASS frame=240 draws=1 exact=256000 bytes=80000 full_bytes=1024000\n"
        body = self.GPU_SESSION.replace("GPU_RETIREMENT PASS", line + "GPU_RETIREMENT PASS").replace("GPU_BYPASS OK", single + "GPU_BYPASS OK")
        r = self.parse(body)["gpu_diagnostics"]["roi"]
        self.assertEqual(r["status"], "validated", r)
        self.assertEqual(r["passes"], 1)
        self.assertEqual(r["bytes"], 23760)
        self.assertEqual(r["reduction_percent"], 97.68)
        self.assertEqual(r["single_triangle_passes"], 1)
        self.assertEqual(r["single_triangle_bytes"], 80000)
        for before, after, expected in (
            ("exact=256000 bytes=", "exact=255999 bytes=", "failed"),
            ("bytes=23760", "bytes=23761", "failed"),
            ("GPU_TAGGED_ROI PASS", "GPU_TAGGED_ROI ERROR", "failed"),
            ("GPU_TAGGED_ROI PASS frame=120", "GPU_TAGGED_ROI PASS frame=121", "incomplete"),
            (line, "", "incomplete"),
            (single, "", "incomplete"),
            ("GPU_BYPASS_ROI PASS frame=240", "GPU_BYPASS_ROI PASS frame=241", "incomplete"),
        ):
            with self.subTest(before=before):
                r = self.parse(body.replace(before, after))["gpu_diagnostics"]["roi"]
                self.assertEqual(r["status"], expected, r)

    def test_gpu_roi_publication_gate(self):
        batch = "GPU_TAGGED_ROI PASS frame=120 draws=8 exact=256000 bytes=23760 full_bytes=1024000\n"
        single = "GPU_BYPASS_ROI_PUBLISH PASS frame=240 draws=1 written=5 bytes=80000 full_bytes=1024000\n"
        body = self.GPU_SESSION.replace("GPU_RETIREMENT PASS", batch + "GPU_RETIREMENT PASS").replace("GPU_BYPASS OK", single + "GPU_BYPASS OK")
        r = self.parse(body)["gpu_diagnostics"]["roi"]
        self.assertEqual(r["status"], "validated", r)
        self.assertEqual(r["single_triangle_mode"], "publication")
        self.assertEqual(r["single_triangle_passes"], 0)
        self.assertEqual(r["single_triangle_publications"], 1)
        self.assertEqual(r["single_triangle_publication_written"], 5)
        self.assertEqual(r["single_triangle_bytes"], 80000)
        for before, after, expected in (
            ("written=5 bytes=", "written=20001 bytes=", "failed"),
            ("bytes=80000", "bytes=80001", "failed"),
            ("draws=1 written=", "draws=2 written=", "failed"),
            ("written=5 bytes=", "written=4 bytes=", "incomplete"),
            ("frame=240 draws=1", "frame=241 draws=1", "incomplete"),
            ("GPU_BYPASS_ROI_PUBLISH PASS", "GPU_BYPASS_ROI_PUBLISH ERROR", "failed"),
            (single, "", "incomplete"),
            (single, single + "GPU_BYPASS_ROI PASS frame=240 draws=1 exact=256000 bytes=80000 full_bytes=1024000\n", "failed"),
        ):
            with self.subTest(before=before):
                r = self.parse(body.replace(before, after))["gpu_diagnostics"]["roi"]
                self.assertEqual(r["status"], expected, r)

    def test_gpu_pilot_metrics(self):
        batch = "GPU_TAGGED_ROI PASS frame=120 draws=8 exact=256000 bytes=23760 full_bytes=1024000\n"
        single = "GPU_BYPASS_ROI_PUBLISH PASS frame=240 draws=1 written=5 bytes=80000 full_bytes=1024000\n"
        metric = "GPU_BYPASS_METRICS frame=240 mode=1 decoded_bytes=65536 upload_bytes=0 qpc_hz=10000000 dispatch_ticks=25000 publish_ticks=1500\n"
        body = self.GPU_SESSION.replace("GPU_RETIREMENT PASS", batch + "GPU_RETIREMENT PASS").replace("GPU_BYPASS OK", single + metric + "GPU_BYPASS OK")
        r = self.parse(body)["gpu_diagnostics"]["metrics"]
        self.assertEqual(r["status"], "validated", r)
        self.assertEqual((r["hits"], r["misses"], r["upload_bytes"], r["timed_samples"]), (1, 0, 0, 1))
        self.assertEqual((r["dispatch_ms"], r["publish_ms"]), (2.5, 0.15))
        for mode in (0, 2):
            r = self.parse(body.replace("mode=1 decoded_bytes=65536 upload_bytes=0", f"mode={mode} decoded_bytes=65536 upload_bytes=65536"))["gpu_diagnostics"]["metrics"]
            self.assertEqual(r["status"], "validated", r)
            self.assertEqual(r["upload_bytes"], 65536)
            self.assertEqual(r["misses" if mode == 2 else "uncached"], 1)
        for before, after, expected in (
            ("mode=1", "mode=3", "failed"),
            ("upload_bytes=0", "upload_bytes=4", "failed"),
            ("decoded_bytes=65536", "decoded_bytes=65540", "failed"),
            ("qpc_hz=10000000", "qpc_hz=0", "failed"),
            ("publish_ticks=1500", "", "failed"),
            ("METRICS frame=240", "METRICS frame=241", "incomplete"),
            (metric, metric + metric, "incomplete"),
            (metric, "", "unavailable"),
        ):
            with self.subTest(before=before):
                r = self.parse(body.replace(before, after))["gpu_diagnostics"]["metrics"]
                self.assertEqual(r["status"], expected, r)
        r = self.parse(body.replace("qpc_hz=10000000 dispatch_ticks=25000 publish_ticks=1500",
                                    "qpc_hz=0 dispatch_ticks=0 publish_ticks=0"))["gpu_diagnostics"]["metrics"]
        self.assertEqual(r["status"], "validated", r)
        self.assertEqual(r["timed_samples"], 0)
        self.assertIsNone(r["dispatch_ms"])
        # Optional newer fields do not invalidate historical logs.
        for suffix, expected in (
            (" fence_wait_valid=1 fence_wait_ticks=20000", "validated"),
            (" fence_wait_valid=0 fence_wait_ticks=0", "validated"),
            (" fence_wait_valid=1 fence_wait_ticks=25001", "failed"),
            (" fence_wait_valid=1", "failed"),
            (" fence_wait_ticks=1", "failed"),
            (" fence_wait_valid=2 fence_wait_ticks=0", "failed"),
            (" fence_wait_valid=0 fence_wait_ticks=1", "failed"),
        ):
            with self.subTest(suffix=suffix):
                r = self.parse(body.replace(metric, metric.rstrip("\n") + suffix + "\n"))["gpu_diagnostics"]["metrics"]
                self.assertEqual(r["status"], expected, r)
                if suffix.endswith("ticks=20000"):
                    self.assertEqual((r["fence_timed_samples"], r["fence_wait_ms"], r["dispatch_excluding_fence_ms"]), (1, 2.0, 0.5))

    def test_gpu_pilot_oracle(self):
        batch = "GPU_TAGGED_ROI PASS frame=120 draws=8 exact=256000 bytes=23760 full_bytes=1024000\n"
        single = "GPU_BYPASS_ROI_PUBLISH PASS frame=240 draws=1 written=5 bytes=80000 full_bytes=1024000\n"
        oracle = "GPU_BYPASS_ORACLE PASS frame=240 cpu_written=6 gpu_written=5 both=5 exact=4 one_lsb=1 edge_color=0 cpu_only=1 gpu_only=0 edge_coverage=1 unexplained=0 outside=0 invalid=0 qpc_hz=10000000 cpu_ticks=45000\n"
        body = self.GPU_SESSION.replace("GPU_RETIREMENT PASS", batch + "GPU_RETIREMENT PASS").replace("GPU_BYPASS OK", oracle + single + "GPU_BYPASS OK")
        r = self.parse(body)["gpu_diagnostics"]["oracle"]
        self.assertEqual(r["status"], "validated", r)
        self.assertEqual((r["exact"], r["edge_coverage"], r["cpu_replay_ms"]), (4, 1, 4.5))
        for before, after, expected in (
            ("ORACLE PASS", "ORACLE DIFFERENCES", "failed"),
            ("unexplained=0 outside=0 invalid=0", "unexplained=1 outside=0 invalid=0", "failed"),
            ("both=5 exact=4", "both=5 exact=3", "failed"),
            ("edge_coverage=1", "edge_coverage=0", "failed"),
            ("qpc_hz=10000000 cpu_ticks=45000", "qpc_hz=0 cpu_ticks=45000", "failed"),
            ("ORACLE PASS frame=240", "ORACLE PASS frame=241", "incomplete"),
            (oracle, "", "unavailable"),
        ):
            with self.subTest(before=before):
                r = self.parse(body.replace(before, after))["gpu_diagnostics"]["oracle"]
                self.assertEqual(r["status"], expected, r)

    def test_gpu_paired_timing(self):
        batch = "GPU_TAGGED_ROI PASS frame=120 draws=8 exact=256000 bytes=23760 full_bytes=1024000\n"
        single = "GPU_BYPASS_ROI_PUBLISH PASS frame=240 draws=1 written=5 bytes=80000 full_bytes=1024000\n"
        oracle = "GPU_BYPASS_ORACLE PASS frame=240 cpu_written=6 gpu_written=5 both=5 exact=4 one_lsb=1 edge_color=0 cpu_only=1 gpu_only=0 edge_coverage=1 unexplained=0 outside=0 invalid=0 qpc_hz=10000000 cpu_ticks=45000\n"
        metric = "GPU_BYPASS_METRICS frame=240 mode=1 decoded_bytes=65536 upload_bytes=0 qpc_hz=10000000 dispatch_ticks=25000 publish_ticks=5000\n"
        body = self.GPU_SESSION.replace("GPU_RETIREMENT PASS", batch + "GPU_RETIREMENT PASS").replace("GPU_BYPASS OK", oracle + metric + single + "GPU_BYPASS OK")
        r = self.parse(body)["gpu_diagnostics"]["paired_timing"]
        self.assertEqual(r["status"], "validated", r)
        self.assertEqual((r["samples"], r["untimed_samples"], r["cpu_replay_ms"], r["gpu_plus_publication_ms"], r["replay_over_gpu_plus_publication"]), (1, 0, 4.5, 3.0, 1.5))
        self.assertEqual(r["by_texture_mode"]["1"]["samples"], 1)
        self.assertIsNone(r["by_texture_mode"]["0"]["replay_over_gpu_plus_publication"])
        r = self.parse(body.replace("qpc_hz=10000000 cpu_ticks=45000", "qpc_hz=20000000 cpu_ticks=45000"))["gpu_diagnostics"]["paired_timing"]
        self.assertEqual(r["status"], "failed")
        r = self.parse(body.replace("qpc_hz=10000000 cpu_ticks=45000", "qpc_hz=0 cpu_ticks=0"))["gpu_diagnostics"]["paired_timing"]
        self.assertEqual(r["status"], "unavailable")
        self.assertEqual(r["samples"], 0)

    def test_gpu_fence_gate(self):
        batch = "GPU_TAGGED_ROI PASS frame=120 draws=8 exact=256000 bytes=23760 full_bytes=1024000\n"
        single = "GPU_BYPASS_ROI_PUBLISH PASS frame=240 draws=1 written=5 bytes=80000 full_bytes=1024000\n"
        oracle = "GPU_BYPASS_ORACLE PASS frame=240 cpu_written=6 gpu_written=5 both=5 exact=4 one_lsb=1 edge_color=0 cpu_only=1 gpu_only=0 edge_coverage=1 unexplained=0 outside=0 invalid=0 qpc_hz=10000000 cpu_ticks=45000\n"
        metric = "GPU_BYPASS_METRICS frame=240 mode=1 decoded_bytes=65536 upload_bytes=0 qpc_hz=10000000 dispatch_ticks=25000 publish_ticks=5000"
        for suffix, expected, code in (
            (" fence_wait_valid=1 fence_wait_ticks=20000", "validated", 0),
            (" fence_wait_valid=1 fence_wait_ticks=0", "validated", 0),
            (" fence_wait_valid=0 fence_wait_ticks=0", "incomplete", 1),
            ("", "unavailable", 1),
            (" fence_wait_valid=1 fence_wait_ticks=25001", "failed", 1),
            (" fence_wait_valid=1", "failed", 1),
        ):
            with self.subTest(suffix=suffix):
                body = self.GPU_SESSION.replace("GPU_RETIREMENT PASS", batch + "GPU_RETIREMENT PASS").replace("GPU_BYPASS OK", oracle + metric + suffix + "\n" + single + "GPU_BYPASS OK")
                r = self.parse(body)["gpu_diagnostics"]["metrics"]["fence"]
                self.assertEqual(r["status"], expected, r)
                if suffix.endswith("ticks=20000"):
                    self.assertEqual((r["samples"], r["missing_samples"], r["wait_ms"], r["dispatch_excluding_wait_ms"], r["wait_share_pct"]), (1, 0, 2.0, 0.5, 80.0))
                    self.assertEqual(r["by_texture_mode"]["1"]["wait_ms"], 2.0)
                    self.assertIsNone(r["by_texture_mode"]["2"]["wait_share_pct"])
                with tempfile.TemporaryDirectory() as directory:
                    path = Path(directory, "ScorchedPlanetFix.log")
                    path.write_text(body, encoding="utf-8")
                    with contextlib.redirect_stdout(io.StringIO()):
                        self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-fence", "--json", str(path)]), code)
                        if expected in ("unavailable", "incomplete"):
                            self.assertEqual(analyzer.main(["--assert-gpu-timing", "--json", str(path)]), 0)

    def test_gpu_cost_gate(self):
        batch = "GPU_TAGGED_ROI PASS frame=120 draws=8 exact=256000 bytes=23760 full_bytes=1024000\n"
        single = "GPU_BYPASS_ROI_PUBLISH PASS frame=240 draws=1 written=5 bytes=80000 full_bytes=1024000\n"
        oracle = "GPU_BYPASS_ORACLE PASS frame=240 cpu_written=6 gpu_written=5 both=5 exact=4 one_lsb=1 edge_color=0 cpu_only=1 gpu_only=0 edge_coverage=1 unexplained=0 outside=0 invalid=0 qpc_hz=10000000 cpu_ticks=45000\n"
        metric = "GPU_BYPASS_METRICS frame=240 mode=1 decoded_bytes=65536 upload_bytes=0 qpc_hz=10000000 dispatch_ticks=25000 publish_ticks=5000 fence_wait_valid=1 fence_wait_ticks=20000\n"
        loop = "GPU_CPU_LOOP frame=120 draws=8 timed_draws=8 qpc_hz=10000000 loop_ticks=40000 replay_ticks=60000\n"
        cost = "GPU_BYPASS_COST frame=240 qpc_hz=10000000 capture_alloc_ticks=1000 snapshot_ticks=3000 scratch_alloc_ticks=500 scratch_free_ticks=500 capture_free_ticks=1000\n"
        body = self.GPU_SESSION.replace("GPU_RETIREMENT PASS", batch + loop + "GPU_RETIREMENT PASS").replace("GPU_BYPASS OK", oracle + metric + single + cost + "GPU_BYPASS OK")
        r = self.parse(body)["gpu_diagnostics"]
        self.assertEqual(r["cpu_loop_timing"]["status"], "validated")
        self.assertEqual((r["cpu_loop_timing"]["original_cpu_loop_ms"], r["cpu_loop_timing"]["immutable_replay_ms"]), (4.0, 6.0))
        self.assertEqual(r["pilot_cost"]["status"], "validated")
        self.assertEqual((r["pilot_cost"]["measured_capture_overhead_ms"], r["pilot_cost"]["measured_gpu_path_ms"], r["pilot_cost"]["replay_over_measured_gpu_path"]), (0.6, 3.6, 1.25))
        self.assertEqual(r["pilot_cost"]["by_texture_mode"]["1"]["measured_gpu_path_ms"], 3.6)
        self.assertEqual(r["pilot_cost"]["snapshot_split"]["status"], "unavailable")
        self.assertEqual(r["pilot_storage"]["status"], "unavailable")
        sampled = r["summaries"]["GPU_BYPASS"]["sampled_frames"]
        split_cost = cost.rstrip() + " prepare_ticks=2000 baseline_copy_ticks=1000\n"
        storage = f"GPU_PILOT_STORAGE allocations=1 reuses={sampled-1}\nGPU_PILOT_STORAGE releases=1 live=0\n"
        full = body.replace(cost, split_cost) + storage
        r = self.parse(full)["gpu_diagnostics"]
        self.assertEqual(r["pilot_cost"]["snapshot_split"]["status"], "validated")
        self.assertEqual((r["pilot_cost"]["snapshot_split"]["prepare_ms"], r["pilot_cost"]["snapshot_split"]["baseline_copy_ms"]), (0.2, 0.1))
        self.assertEqual(r["pilot_storage"]["status"], "validated")
        self.assertEqual(r["batch_cost"]["status"], "unavailable")
        batch_cost = "GPU_BATCH_COST frame=120 draws=8 textures=2 decoded_bytes=131072 qpc_hz=10000000 cpu_loop_ticks=40000 dispatch_ticks=12500 fence_wait_ticks=7500\n"
        qualified = full.replace(loop, loop + batch_cost)
        b = self.parse(qualified)["gpu_diagnostics"]["batch_cost"]
        self.assertEqual(b["status"], "validated", b)
        self.assertEqual((b["waves"], b["draws"], b["cpu_loop_ms"], b["gpu_dispatch_ms"],
                          b["fence_wait_ms"], b["cpu_over_dispatch"], b["gpu_faster_waves"]),
                         (1, 8, 4.0, 1.25, 0.75, 3.2, 1))
        self.assertEqual(b["by_draw_count"]["8-15"]["dispatch_ms_per_draw"], 0.15625)
        self.assertIsNone(b["by_draw_count"]["24-32"]["gpu_dispatch_ms"])
        self.assertEqual(b["fence_share_pct"], 60.0)
        self.assertEqual(self.parse(qualified)["gpu_diagnostics"]["batch_path"]["status"], "unavailable")
        path_cost = "GPU_BATCH_PATH frame=120 draws=8 tested=1 errors=0 qpc_hz=10000000 prepare_ticks=3000 publish_ticks=2000\n"
        measured = qualified.replace(batch_cost, batch_cost + path_cost)
        r = self.parse(measured)["gpu_diagnostics"]["batch_path"]
        self.assertEqual(r["status"], "validated", r)
        self.assertEqual((r["prepare_ms"], r["private_publish_ms"], r["measured_path_ms"], r["faster_waves"]), (0.3, 0.2, 1.75, 1))
        geom = "GPU_BYPASS_GEOMETRY frame=240 box_pixels=16384 roi_pixels=20000 area_proxy=8000 flags=73\n"
        geometry_session = measured.replace(metric, geom + metric)
        g = self.parse(geometry_session)["gpu_diagnostics"]["pilot_geometry"]
        self.assertEqual(g["status"], "validated", g)
        self.assertEqual((g["samples"], g["faster_than_replay"], g["at_least_5pct_less_time"]), (1, 1, 1))
        self.assertEqual(g["rows"][0]["measured_gpu_path_ms"], 3.6)
        self.assertEqual(g["by_box_pixels"]["16384-32767"]["samples"], 1)
        cal = "GPU_PILOT_CALIBRATION frame=240 bin=1 prior=0 recommend_gpu=0 valid=1 qpc_hz=10000000 replay_ticks=45000 path_ticks=36000 oracle_ticks=46000 next=1\n"
        calibrated = geometry_session.replace(geom, geom + cal)
        cr = self.parse(calibrated)["gpu_diagnostics"]["pilot_calibration"]
        self.assertEqual(cr["status"], "validated", cr)
        self.assertEqual(cr["rows"][0]["path_plus_oracle_ms"], 8.2)
        self.assertEqual(cr["final_streaks"], [0, 1, 0])
        phase = "GPU_PILOT_ORACLE_PHASE frame=240 valid=1 qpc_hz=10000000 allocate_ticks=300 compare_ticks=500 other_ticks=200\n"
        split = calibrated.replace(cal, cal + phase)
        report = self.parse(split)["gpu_diagnostics"]["pilot_oracle_phases"]
        self.assertEqual(report["status"], "validated", report)
        self.assertEqual((report["allocate_ms"], report["replay_ms"], report["compare_ms"], report["other_ms"], report["oracle_ms"]),
                         (0.03, 4.5, 0.05, 0.02, 4.6))
        for log, expected in (
            (split, "validated"),
            (calibrated, "unavailable"),
            (split.replace(phase, phase + phase), "failed"),
            (split.replace("allocate_ticks=300", "allocate_ticks=301"), "failed"),
            (split.replace("other_ticks=200", "other_ticks=-1"), "failed"),
            (split.replace("ORACLE_PHASE frame=240", "ORACLE_PHASE frame=241"), "failed"),
            (split.replace(phase, phase.replace("valid=1 qpc_hz=10000000 allocate_ticks=300 compare_ticks=500 other_ticks=200", "valid=0 qpc_hz=0 allocate_ticks=0 compare_ticks=0 other_ticks=0")), "incomplete"),
        ):
            self.assertEqual(self.parse(log)["gpu_diagnostics"]["pilot_oracle_phases"]["status"], expected)
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory, "ScorchedPlanetFix.log")
                path.write_text(log, encoding="utf-8")
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-oracle-phases", "--json", str(path)]), 0 if expected == "validated" else 1)
                    self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-calibration", "--json", str(path)]), 0)
        for log, expected in (
            (calibrated, "validated"),
            (geometry_session, "unavailable"),
            (calibrated.replace(cal, cal + cal), "failed"),
            (calibrated.replace("prior=0 recommend_gpu=0", "prior=3 recommend_gpu=1"), "failed"),
            (calibrated.replace("path_ticks=36000", "path_ticks=36001"), "failed"),
            (calibrated.replace("oracle_ticks=46000", "oracle_ticks=44000"), "failed"),
            (calibrated.replace("oracle_ticks=46000 next=1", "oracle_ticks=46000 next=0"), "failed"),
            (calibrated.replace(cal, cal.replace("valid=1 qpc_hz=10000000 replay_ticks=45000 path_ticks=36000 oracle_ticks=46000 next=1", "valid=0 qpc_hz=0 replay_ticks=0 path_ticks=0 oracle_ticks=0 next=0")), "incomplete"),
        ):
            self.assertEqual(self.parse(log)["gpu_diagnostics"]["pilot_calibration"]["status"], expected)
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory, "ScorchedPlanetFix.log")
                path.write_text(log, encoding="utf-8")
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-calibration", "--json", str(path)]), 0 if expected == "validated" else 1)
                    self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-geometry", "--json", str(path)]), 0)
        self.assertEqual(g["by_area_proxy"]["4096-16383"], {"samples": 1, "faster_than_replay": 1, "at_least_5pct_less_time": 1})
        self.assertEqual(g["by_area_proxy_and_texture_mode"]["4096-16383"]["1"]["samples"], 1)
        self.assertEqual(g["by_area_proxy_and_texture_mode"]["4096-16383"]["2"]["samples"], 0)
        for area, group in ((0, "0-4095"), (4095, "0-4095"), (4096, "4096-16383"),
                            (16383, "4096-16383"), (16384, "16384+")):
            with self.subTest(area=area):
                report = self.parse(geometry_session.replace("area_proxy=8000", f"area_proxy={area}"))["gpu_diagnostics"]["pilot_geometry"]
                self.assertEqual(report["status"], "validated")
                self.assertEqual(report["by_area_proxy"][group]["samples"], 1)
                self.assertEqual(sum(r["samples"] for r in report["by_area_proxy"].values()), 1)
        slower = geometry_session.replace("cpu_ticks=45000", "cpu_ticks=35000")
        self.assertEqual(self.parse(slower)["gpu_diagnostics"]["pilot_geometry"]["by_area_proxy"]["4096-16383"]["faster_than_replay"], 0)
        for log, expected in (
            (geometry_session, "validated"),
            (measured, "unavailable"),
            (geometry_session.replace(geom, geom + geom), "failed"),
            (geometry_session.replace("box_pixels=16384", "box_pixels=16383"), "failed"),
            (geometry_session.replace("roi_pixels=20000", "roi_pixels=20001"), "failed"),
            (geometry_session.replace("area_proxy=8000", "area_proxy=20000"), "failed"),
            (geometry_session.replace("flags=73", "flags=64"), "failed"),
            (geometry_session.replace("area_proxy=8000", "area_proxy=-1"), "failed"),
            (geometry_session.replace("GEOMETRY frame=240", "GEOMETRY frame=241"), "failed"),
        ):
            self.assertEqual(self.parse(log)["gpu_diagnostics"]["pilot_geometry"]["status"], expected)
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory, "ScorchedPlanetFix.log")
                path.write_text(log, encoding="utf-8")
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-geometry", "--json", str(path)]), 0 if expected == "validated" else 1)
                    self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-batch-path", "--json", str(path)]), 0)
        for changed, expected in (
            (qualified, "unavailable"),
            (measured.replace("tested=1 errors=0", "tested=1 errors=1"), "failed"),
            (measured.replace("publish_ticks=2000", "publish_ticks=4294967295"), "failed"),
            (measured.replace("GPU_BATCH_PATH frame=120", "GPU_BATCH_PATH frame=121"), "failed"),
            (measured.replace("prepare_ticks=3000 ", ""), "failed"),
            (measured.replace(path_cost, path_cost + path_cost), "failed"),
            (measured.replace(path_cost, path_cost.replace("tested=1 errors=0 qpc_hz=10000000 prepare_ticks=3000 publish_ticks=2000",
                                                           "tested=0 errors=0 qpc_hz=0 prepare_ticks=0 publish_ticks=0")), "incomplete"),
        ):
            self.assertEqual(self.parse(changed)["gpu_diagnostics"]["batch_path"]["status"], expected)
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory, "ScorchedPlanetFix.log")
                path.write_text(changed, encoding="utf-8")
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-batch-path", "--json", str(path)]), 1)
                    self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-batch", "--json", str(path)]), 0)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory, "ScorchedPlanetFix.log")
            path.write_text(measured, encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-batch-path", "--json", str(path)]), 0)
        for changed, expected in (
            (full, "unavailable"),
            (qualified.replace("cpu_loop_ticks=40000", "cpu_loop_ticks=39999"), "failed"),
            (qualified.replace("textures=2 decoded_bytes", "textures=9 decoded_bytes"), "failed"),
            (qualified.replace("fence_wait_ticks=7500", "fence_wait_ticks=12501"), "failed"),
            (qualified.replace(" decoded_bytes=131072", ""), "failed"),
            (qualified.replace(batch_cost, batch_cost + batch_cost), "incomplete"),
            (qualified.replace("GPU_BATCH_COST frame=120", "GPU_BATCH_COST frame=121"), "incomplete"),
            (qualified.replace(batch_cost, batch_cost.replace("qpc_hz=10000000 cpu_loop_ticks=40000 dispatch_ticks=12500 fence_wait_ticks=7500",
                                                              "qpc_hz=0 cpu_loop_ticks=0 dispatch_ticks=0 fence_wait_ticks=0")), "incomplete"),
        ):
            self.assertEqual(self.parse(changed)["gpu_diagnostics"]["batch_cost"]["status"], expected)
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory, "ScorchedPlanetFix.log")
                path.write_text(changed, encoding="utf-8")
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-batch", "--json", str(path)]), 1)
                    self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-storage", "--json", str(path)]), 0)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory, "ScorchedPlanetFix.log")
            path.write_text(qualified, encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-batch", "--json", str(path)]), 0)
        for changed in (body, full.replace("baseline_copy_ticks=1000", "baseline_copy_ticks=1001"),
                        full.replace(" prepare_ticks=2000", ""), full.replace("live=0", "live=1"),
                        full.replace("releases=1", "releases=0"), full.replace(f"reuses={sampled-1}", f"reuses={sampled}"),
                        full + storage):
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory, "ScorchedPlanetFix.log")
                path.write_text(changed, encoding="utf-8")
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-storage", "--json", str(path)]), 1)
                    self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-cost", "--json", str(path)]), 0)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory, "ScorchedPlanetFix.log")
            path.write_text(full, encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-storage", "--json", str(path)]), 0)
        for old, new, key, status in (
            (loop, "", "cpu_loop_timing", "unavailable"),
            (loop, loop.replace("timed_draws=8", "timed_draws=7"), "cpu_loop_timing", "failed"),
            (loop, loop.replace("qpc_hz=10000000 loop_ticks=40000 replay_ticks=60000", "qpc_hz=0 loop_ticks=0 replay_ticks=0"), "cpu_loop_timing", "incomplete"),
            (loop, loop.replace("frame=120", "frame=121"), "cpu_loop_timing", "incomplete"),
            (cost, "", "pilot_cost", "unavailable"),
            (cost, cost + cost, "pilot_cost", "failed"),
            (cost, cost.replace("qpc_hz=10000000", "qpc_hz=20000000"), "pilot_cost", "failed"),
            (cost, cost.replace("capture_alloc_ticks=1000 ", ""), "pilot_cost", "failed"),
            (cost, cost.replace("frame=240", "frame=241"), "pilot_cost", "failed"),
        ):
            with self.subTest(key=key, status=status):
                changed = body.replace(old, new)
                r = self.parse(changed)["gpu_diagnostics"]
                self.assertEqual(r[key]["status"], status, r[key])
                with tempfile.TemporaryDirectory() as directory:
                    path = Path(directory, "ScorchedPlanetFix.log")
                    path.write_text(changed, encoding="utf-8")
                    with contextlib.redirect_stdout(io.StringIO()):
                        self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-cost", "--json", str(path)]), 1)
                        self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-fence", "--json", str(path)]), 0)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory, "ScorchedPlanetFix.log")
            path.write_text(body, encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(analyzer.main(["--assert-clean", "--assert-gpu-cost", "--json", str(path)]), 0)

    def test_gpu_malformed_bypass_record(self):
        r = self.parse(self.GPU_SESSION.replace("GPU_BYPASS OK frame=240 written=5",
                                               "GPU_BYPASS OK written=5"))["gpu_diagnostics"]
        self.assertEqual(r["status"], "failed", r)
        self.assertEqual(r["roi"]["status"], "incomplete")
        self.assertTrue(any("incomplete" in e for e in r["errors"]))

    def test_gpu_legacy_and_truncation(self):
        self.assertEqual(self.parse("msiInit width=640\n")["gpu_diagnostics"]["status"], "unavailable")
        r = self.parse(self.GPU_SESSION.split("GPU_DEFER_AUDIT")[0])["gpu_diagnostics"]
        self.assertNotEqual(r["status"], "validated")
        old = "\n".join(line for line in self.GPU_SESSION.splitlines() if not line.startswith(("GPU_DUAL_VIEW", "GPU_DEFER_STRICT")))
        self.assertEqual(self.parse(old)["gpu_diagnostics"]["status"], "incomplete")

    def test_clean_exit_with_normal_null_global(self):
        r = self.parse("""msiInit width=640 height=400 planes=16 zbuffer=0 debug=0
GAME_GLOBAL_50DCD0 phase=pre_callback frame=0 ptr=0x00000000 prior_ptr=0xFFFFFFFF counter_50DCC0=0x00000000 callback_depth=0
GAME_GLOBAL_50DCD0 phase=pre_frame_present frame=7 ptr=0x00DE0540 prior_ptr=0x00000000 counter_50DCC0=0x00000001 callback_depth=0
GAME_GLOBAL_50DCD0 phase=texture_alloc frame=148 ptr=0x00000000 prior_ptr=0x00DE0540 counter_50DCC0=0x00000007 callback_depth=1
INPUT_PUMP_STATS nested_deferred= 12 frame= 360
GAME_WINDOW_EVENTS forwarded= 300 input_msgs= 28
msiExit total_frames= 901 triangles= 10000
MSI_HEAP_TRACKER exit_live= 0 peak_live= 97
SHUTDOWN_COMPLETE elapsed_ms= 9
SESSION_TIMING elapsed_ms= 19432 render_ms= 4012
""")
        self.assertEqual(r["status"], "clean_exit")
        self.assertEqual(r["frames"], 901)
        self.assertEqual(r["heap_peak_live"], 97)
        self.assertEqual(r["game_global_null_changes_observed"], 1)
        self.assertEqual(r["game_global_nonnull_changes_observed"], 1)
        self.assertEqual(r["nested_deferred_last_sample"], 12)

    def test_null_dereference_with_stack(self):
        r = self.parse("""msiInit width=640 height=400 planes=16 zbuffer=0 debug=0
FIRST_CHANCE_AV #1 code=0xC0000005 ip=0x0046D76D operation=0 address=0x0000000C module=game.exe
AV_REGISTERS eax=0x00000007 ebx=0x00000000 edx=0x00000000 elapsed_ms=10622
AV_INPUT_CONTEXT endframe_depth=0 guest_callback_depth=0 last_msg=0x00000020 last_frame=524 last_msg_age_ms=66
AV_HEAP_TRACKER live=80 capacity=256 peak_live=81
FIRST_CHANCE_AV #2 code=0xC0000005 ip=0x0046D76D operation=0 address=0x0000000C module=game.exe
""")
        self.assertEqual(r["status"], "crash_observed")
        self.assertEqual(r["first_chance_av_count"], 2)
        self.assertEqual(r["av_sites"], [{"ip":"0x0046d76d", "address":"0x0000000c"}])
        self.assertEqual(r["heap_av_live"], 80)
        self.assertEqual(r["last_av_context"]["guest_callback_depth"], 0)

    def test_av_is_not_erased_by_later_teardown(self):
        r = self.parse("""FIRST_CHANCE_AV #1 code=0xC0000005 ip=0x0048585B operation=0 address=0x00000044
msiExit total_frames= 22 triangles= 12
MSI_HEAP_TRACKER exit_live= 0 peak_live= 0
SHUTDOWN_COMPLETE elapsed_ms= 2
""")
        self.assertEqual(r["status"], "crash_observed")

    def test_truncated_log_is_not_clean(self):
        r = self.parse("msiExit total_frames= 512 triangles= 123\nMSI_HEAP_TRACKER exit_live= 0 peak_live= 97\n")
        self.assertEqual(r["status"], "incomplete")

    def test_exit_with_live_texture_heaps(self):
        r = self.parse("msiExit total_frames= 512 triangles= 123\nMSI_HEAP_TRACKER exit_live= 3 peak_live= 97\nSHUTDOWN_COMPLETE elapsed_ms= 5\n")
        self.assertEqual(r["status"], "exit_with_live_heaps")

    def test_exit_without_heap_info(self):
        r = self.parse("msiExit total_frames= 512 triangles= 123\nSHUTDOWN_COMPLETE elapsed_ms= 5\n")
        self.assertEqual(r["status"], "clean_exit_heap_unknown")

    def test_space_guard_decision_samples_preserve_crash_classification(self):
        r = self.parse("""msiInit width=640 height=400 planes=16 zbuffer=0 debug=0
TRANSITION_SPACE_CHAR_EVAL frame=40 heap_live=12 heap_age_ms=95 scene_global=0x00000000 signature_ok=1 callback_depth=0 suppress=1
TRANSITION_SPACE_CHAR_IGNORED count=1 frame=40
TRANSITION_SPACE_CHAR_EVAL frame=75 heap_live=12 heap_age_ms=1600 scene_global=0x00F40920 signature_ok=1 callback_depth=0 suppress=0
msiExit total_frames=100 triangles=150
MSI_HEAP_TRACKER exit_live=0 peak_live=12
SHUTDOWN_COMPLETE elapsed_ms=8
""")
        self.assertEqual(r["status"], "clean_exit")
        self.assertEqual(r["space_char_evaluations"], 2)
        self.assertEqual(r["space_char_suppressed"], 1)
        self.assertEqual(r["last_space_char_evaluation"]["suppress"], 0)
        self.assertEqual(r["last_space_char_evaluation"]["heap_age_ms"], 1600)
        broken = self.parse("""TRANSITION_SPACE_CHAR_EVAL frame=58 heap_live=18 heap_age_ms=78 scene_global=0x00000000 signature_ok=1 callback_depth=0 suppress=0
FIRST_CHANCE_AV #1 code=0xC0000005 ip=0x0046D76D operation=0 address=0x0000000C
""")
        self.assertEqual(broken["status"], "crash_observed")
        self.assertEqual(broken["space_char_suppressed"], 0)

    def test_runtime_host_metadata_from_standalone_log(self):
        native = self.parse("""SYS-OS: runtime=Windows native
SYS-WINE: not detected
SYS-HOST: OS=Windows
SYS-PROTON: not detected (native Windows)
msiInit width=640 height=400 planes=16 zbuffer=0 debug=0
msiExit total_frames=40 triangles=80
MSI_HEAP_TRACKER exit_live=0 peak_live=0
SHUTDOWN_COMPLETE elapsed_ms=2
""")
        self.assertEqual(native["runtime_platform"], "Windows native")
        self.assertIsNone(native["runtime_wine_version"])
        self.assertEqual(native["runtime_host_os"], "Windows")
        self.assertEqual(native["runtime_proton_hint"], "not detected (native Windows)")
        self.assertEqual(native["status"], "clean_exit")

        wine = self.parse("""SYS-OS: runtime=Wine (Win32 compatibility layer)
SYS-WINE: version=11.19
SYS-HOST: OS=Linux
SYS-PROTON: Steam compatibility environment=yes (environment hint, unverified)
msiInit width=640 height=400 planes=16 zbuffer=0 debug=0
FIRST_CHANCE_AV #1 code=0xC0000005 ip=0x0048302D operation=0 address=0x0000000C
""")
        self.assertEqual(wine["runtime_platform"], "Wine (Win32 compatibility layer)")
        self.assertEqual(wine["runtime_wine_version"], "11.19")
        self.assertEqual(wine["runtime_host_os"], "Linux")
        self.assertTrue(wine["runtime_proton_hint"].startswith("Steam compatibility environment=yes"))
        self.assertEqual(wine["status"], "crash_observed")

        old = self.parse("msiInit width=640 height=400 planes=16 zbuffer=0 debug=0\n")
        self.assertIsNone(old["runtime_platform"])
        self.assertIsNone(old["runtime_proton_hint"])

    def test_missing_file(self):
        r = analyzer.parse_log(Path("totally_nonexistent_scorched_runtime_log.txt"))
        self.assertEqual(r["status"], "unreadable")


    def test_opacity_legacy_log_unavailable(self):
        self.assertEqual(self.parse("msiInit width=640\n")["opacity_audit"]["status"], "unavailable")

    def test_opacity_opaque_exit(self):
        r = self.parse("""msiInit width=640
msiExit total_frames= 20 triangles= 500
msiExit total_zplanes= 10 parameter_updates= 50
MSI_OPACITY_BEGIN scope=exit frame=20
MSI_OPACITY value=100 triangles=500 zplanes=10
MSI_OPACITY_END
""")["opacity_audit"]
        self.assertEqual(r["status"], "opaque_only")
        self.assertFalse(r["intermediate_requested"])
        self.assertTrue(r["exit_totals_checked"])

    def test_opacity_mixed_values(self):
        r = self.parse("""MSI_OPACITY_BEGIN scope=F12 frame=20
MSI_OPACITY value=0 triangles=1 zplanes=0
MSI_OPACITY value=50 triangles=3 zplanes=2
MSI_OPACITY value=100 triangles=5 zplanes=9
MSI_OPACITY value=255 triangles=0 zplanes=1
MSI_OPACITY_END
""")["opacity_audit"]
        self.assertEqual(r["status"], "nonopaque_requested")
        self.assertTrue(r["intermediate_requested"])
        self.assertTrue(r["zero_requested"])
        self.assertTrue(r["out_of_range_requested"])
        self.assertEqual(r["totals"], {"triangles": 9, "zplanes": 12})

    def test_opacity_no_calls(self):
        r = self.parse("MSI_OPACITY_BEGIN scope=F12 frame=1\nMSI_OPACITY_END\n")["opacity_audit"]
        self.assertEqual(r["status"], "no_calls")

    def test_opacity_truncated_snapshot_overrides_older(self):
        r = self.parse("""MSI_OPACITY_BEGIN scope=F12 frame=20
MSI_OPACITY value=100 triangles=500 zplanes=10
MSI_OPACITY_END
MSI_OPACITY_BEGIN scope=F12 frame=30
MSI_OPACITY value=100 triangles=600 zplanes=20
""")["opacity_audit"]
        self.assertEqual(r["status"], "incomplete")

    def test_opacity_invalid_bins(self):
        for rows in (
            "MSI_OPACITY value=256 triangles=1 zplanes=0",
            "MSI_OPACITY value=100 triangles=0 zplanes=0",
            "MSI_OPACITY value=100 triangles=1 zplanes=0\nMSI_OPACITY value=100 triangles=1 zplanes=0",
            "MSI_OPACITY value=100 triangles=4294967295 zplanes=0 saturated=1",
            "MSI_OPACITY value=100 triangles=1 zplanes=0 saturated=1",
        ):
            with self.subTest(rows=rows):
                r = self.parse("MSI_OPACITY_BEGIN scope=F12 frame=20\n" + rows + "\nMSI_OPACITY_END\n")["opacity_audit"]
                self.assertEqual(r["status"], "invalid")
                self.assertIsNone(r["intermediate_requested"])

    def test_opacity_exit_totals_mismatch(self):
        r = self.parse("""msiInit width=640
msiExit total_frames= 20 triangles= 500
msiExit total_zplanes= 10 parameter_updates= 50
MSI_OPACITY_BEGIN scope=exit frame=20
MSI_OPACITY value=100 triangles=499 zplanes=10
MSI_OPACITY_END
""")["opacity_audit"]
        self.assertEqual(r["status"], "invalid")

    def test_opacity_malformed_records_and_nested_headers(self):
        for body in (
            "MSI_OPACITY_BEGIN scope=F12 frame=20\nMSI_OPACITY bogus\nMSI_OPACITY_END\n",
            "MSI_OPACITY_BEGIN scope=F12 frame=20\nMSI_OPACITY_BEGIN scope=F12 frame=21\nMSI_OPACITY_END\n",
            "MSI_OPACITY_END\n",
        ):
            with self.subTest(body=body):
                self.assertEqual(self.parse(body)["opacity_audit"]["status"], "invalid")

    def test_opacity_reset_on_reinit(self):
        r = self.parse("""msiInit width=640
MSI_OPACITY_BEGIN scope=F12 frame=20
MSI_OPACITY value=50 triangles=2 zplanes=0
MSI_OPACITY_END
msiInit width=640
""")["opacity_audit"]
        self.assertEqual(r["status"], "unavailable")

if __name__ == "__main__":
    unittest.main()
