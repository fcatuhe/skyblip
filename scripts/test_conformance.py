#!/usr/bin/env python3
import pathlib
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import conformance  # noqa: E402

SPEC = """## TABLE OF CONTENTS

## SUBPART C - PHYSICAL LAYER

### ADS-L.4.SRD860.C.1 Introduction

#### ADS-L.4.SRD860.C.2.5 Frequency Diversity

## SUBPART G - APPLICATION LAYER

#### ADS-L.4.SRD860.G.1.16 Velocity Accuracy

#### ADS-L.4.SRD860.G.1.16 Transmit Rate and Timing

## SUBPART H - CREDITS

## APPENDIX \u2013 PERFORMANCE INFORMATION

## APPENDIX \u2013 DECLARATION OF CONFORMITY
"""

EN300220 = """# a comment line
EN 300 220-1 5.21.1 Description
"""

VERSION = 'inline constexpr char kVersion[] = "1.0.0";\n' \
          'inline constexpr char kSpecification[] = "ADS-L 4 SRD-860 Issue 2";\n'

COMPONENT = "protocols/adsl/test/conformance/test_physical.cpp"
DEVICE = "test/adsl/test_physical.cpp"
UNIT = "protocols/adsl/test/test_packet.cpp"
PART1 = "test/en300220/test_part1.cpp"

PASSED = [
    (DEVICE, "ADS-L.4.SRD860.C.2.5: consecutive Traffic transmissions change frequency"),
    (COMPONENT, "ADS-L.4.SRD860.C.2.5: the two channels are 868.2 and 868.4 MHz"),
    (DEVICE, "ADS-L.4.SRD860.G.1.16: Traffic goes out at 1 Hz airborne"),
    (DEVICE, "ADS-L.4.SRD860.APPENDIX: the transmitter sits inside the nominal power"),
    (PART1, "EN 300 220-1 5.21.1: a burst goes out below the CCA threshold"),
    (UNIT, "adsl: a frame survives one flipped bit"),
]
SKIPPED = [
    (COMPONENT, "ADS-L.4.SRD860.C.1: ADS-L runs on two bands",
     "prose: an introduction to the bands"),
    (UNIT, "adsl: a frame survives two flipped bits", "optional: no second repair pass"),
]


def rendered():
    return conformance.render_adsl(PASSED, SKIPPED, SPEC, EN300220, VERSION)


class AdslConformance(unittest.TestCase):
    def test_the_header_counts_the_clauses_and_the_clause_cases_alone(self):
        self.assertIn("skyBlip's ADS-L implementation 1.0.0, read against ADS-L 4 SRD-860 Issue 2",
                      rendered())
        self.assertIn("Each of the specification's 3 clause headings is below", rendered())
        self.assertIn("4 pass and 1 are skipped (1 prose)", rendered())

    def test_sections_follow_the_specification_and_drop_the_empty_ones(self):
        headings = [line for line in rendered().splitlines() if line.startswith("## ")]
        self.assertEqual(headings, [
            "## SUBPART C - PHYSICAL LAYER",
            "## SUBPART G - APPLICATION LAYER",
            "## APPENDIX - PERFORMANCE INFORMATION",
            "## EN 300 220, the standard D.3 names",
            "## The stack's own tests",
        ])

    def test_a_clause_lists_the_component_before_the_device_with_each_file(self):
        text = rendered()
        self.assertIn(f"### ADS-L.4.SRD860.C.2.5 Frequency Diversity\n\n"
                      f"`{COMPONENT}`\n"
                      "- the two channels are 868.2 and 868.4 MHz\n\n"
                      f"`{DEVICE}`\n"
                      "- consecutive Traffic transmissions change frequency", text)

    def test_a_skipped_case_says_why_under_its_clause(self):
        self.assertIn("### ADS-L.4.SRD860.C.1 Introduction\n\n"
                      f"`{COMPONENT}`\n"
                      "- ADS-L runs on two bands\n"
                      "  > Skipped, prose: an introduction to the bands", rendered())

    def test_two_clauses_with_one_number_share_one_heading(self):
        text = rendered()
        self.assertEqual(text.count("### ADS-L.4.SRD860.G.1.16"), 1)
        self.assertIn("Issue 2 gives the same number to Transmit Rate and Timing", text)

    def test_the_appendix_the_unit_tests_and_en_300_220_have_their_cases(self):
        text = rendered()
        self.assertIn("### ADS-L.4.SRD860.APPENDIX Performance information\n\n"
                      f"`{DEVICE}`\n"
                      "- the transmitter sits inside the nominal power", text)
        self.assertIn("### EN 300 220-1 5.21.1 Description\n\n"
                      f"`{PART1}`\n"
                      "- a burst goes out below the CCA threshold", text)
        self.assertIn(f"### `{UNIT}`\n\n**adsl**\n\n"
                      "- a frame survives one flipped bit\n"
                      "- a frame survives two flipped bits\n"
                      "  > Skipped, optional: no second repair pass", text)

    def test_an_en_300_220_case_without_a_clause_stops_the_report(self):
        stray = PASSED + [(PART1, "EN 300 220-9 1.1: a clause the list does not hold")]
        with self.assertRaisesRegex(ValueError, r"no clause.*EN 300 220-9 1\.1"):
            conformance.render_adsl(stray, SKIPPED, SPEC, EN300220, VERSION)

    def test_a_case_outside_the_report_paths_stops_the_report(self):
        stray = PASSED + [("test/core/test_other.cpp", "adsl: an unrelated check")]
        with self.assertRaisesRegex(ValueError, r"no place.*test/core/test_other\.cpp"):
            conformance.render_adsl(stray, SKIPPED, SPEC, EN300220, VERSION)


MODEL_LISTING = """ADS-L.4.SRD860.C.2.5 Schedule.Alternates: positions alternate channel
ADS-L.4.SRD860.G.1.16 Schedule.Cadence: positions go every second in flight
"""

MODEL_CONFIG = """CONSTANTS
    Step = 2
SPECIFICATION Spec
INVARIANTS
    TypeOK
    Alternates
PROPERTY Cadence
"""


class ModelClaims(unittest.TestCase):
    def claims(self, listing=MODEL_LISTING, config=MODEL_CONFIG):
        return conformance.model_claims(listing, lambda model: config)

    def test_a_model_claim_follows_the_test_files_under_its_clause(self):
        text = conformance.render_adsl(PASSED, SKIPPED, SPEC, EN300220, VERSION, self.claims())
        self.assertIn(f"`{DEVICE}`\n"
                      "- consecutive Traffic transmissions change frequency\n\n"
                      "`test/tla/Schedule.tla`\n"
                      "- positions alternate channel (`Alternates`)", text)
        self.assertIn("4 pass and 1 are skipped (1 prose). TLC checks 2 more claims", text)

    def test_a_property_the_configuration_does_not_check_stops_the_report(self):
        listing = MODEL_LISTING + "ADS-L.4.SRD860.C.5 Schedule.InsideTheSlot: a burst ends in time\n"
        with self.assertRaisesRegex(ValueError, r"Schedule\.cfg does not check InsideTheSlot"):
            self.claims(listing=listing)

    def test_a_property_checked_under_no_clause_stops_the_report(self):
        config = MODEL_CONFIG + "INVARIANT Quiet\n"
        with self.assertRaisesRegex(ValueError, r"no clause names: Schedule\.Quiet"):
            self.claims(config=config)

    def test_a_model_claim_naming_no_clause_of_the_specification_stops_the_report(self):
        listing = "ADS-L.4.SRD860.Z.9 Schedule.Alternates: positions alternate channel\n" \
                  "ADS-L.4.SRD860.G.1.16 Schedule.Cadence: positions go every second in flight\n"
        with self.assertRaisesRegex(ValueError, r"no clause.*ADS-L\.4\.SRD860\.Z\.9"):
            conformance.render_adsl(PASSED, SKIPPED, SPEC, EN300220, VERSION,
                                    self.claims(listing=listing))

    def test_a_malformed_line_is_named(self):
        with self.assertRaisesRegex(ValueError, r"clauses\.txt:3: not a model claim: Schedule"):
            self.claims(listing=MODEL_LISTING + "Schedule\n")


ADSB_CLAUSES = """# Receive-side clauses with an interleaved appendix entry
DO-260B 2.2.4.3.4 Receiver Signal Processing
DO-260B A.1.7.9.2 Emitter Centered Local Decoding
DO-260B 2.2.4.3.4.7 Message Reception
"""
ADSB_VERSION = 'inline constexpr char kVersion[] = "1.0.0";\n'
ADSB_COMPONENT = "protocols/adsb/test/conformance/test_reception.cpp"
ADSB_CPR = "protocols/adsb/test/conformance/test_cpr.cpp"
ADSB_DEVICE = "test/adsb/test_receiver.cpp"
ADSB_PASSED = [
    (ADSB_DEVICE, "DO-260B 2.2.4.3.4.7: a framed burst reaches the decoder"),
    (ADSB_COMPONENT, "DO-260B 2.2.4.3.4.7: a frame with valid parity is accepted"),
    (ADSB_CPR, "DO-260B A.1.7.9.2: the previous fix anchors local decoding"),
]
ADSB_SKIPPED = [
    (ADSB_DEVICE, "DO-260B 2.2.4.3.4: the receiver meets its sensitivity target",
     "unmeasured: no bench measurement yet"),
]
ADSB_MARKED = [
    ("test/adsb/clauses.txt", "DO-260B 2.2.4.3.4.7: a doubtful bit is repaired",
     "not implemented: the radio hands up no doubtful bit"),
]


class AdsbConformance(unittest.TestCase):
    def setUp(self):
        with tempfile.TemporaryDirectory() as directory:
            listing = pathlib.Path(directory, "clauses.txt")
            listing.write_text(ADSB_CLAUSES, encoding="utf-8")
            self.clauses, _ = conformance.do260b_clauses(listing)

    def rendered(self, passed=ADSB_PASSED, skipped=ADSB_SKIPPED, marked=ADSB_MARKED):
        return conformance.render_adsb(passed, skipped, marked, self.clauses,
                                       ADSB_VERSION)

    def test_the_header_limits_the_report_to_the_receive_side_and_counts_the_cases(self):
        text = self.rendered()
        self.assertIn("ADS-B implementation 1.0.0", text)
        self.assertIn("RTCA DO-260B draft 4.2 (1090-WP30-18)", text)
        self.assertIn("3 receive-side clauses", text)
        self.assertIn("test Bravo's driver against an LR2021 radio model", text)
        self.assertIn("passed 3 cases and makes no claim on 2 (1 not implemented, 1 unmeasured): "
                      "1 cases it skipped and 1 clauses `clauses.txt` marks", text)
        self.assertNotIn("EN 300 220", text)

    def test_each_section_appears_once_and_its_clauses_follow_the_listing(self):
        self.assertEqual([line for line in self.rendered().splitlines() if line.startswith("##")], [
            "## Section 2",
            "### DO-260B 2.2.4.3.4 Receiver Signal Processing",
            "### DO-260B 2.2.4.3.4.7 Message Reception",
            "## Appendix A",
            "### DO-260B A.1.7.9.2 Emitter Centered Local Decoding",
        ])

    def test_a_clause_lists_the_component_before_the_device_with_each_file(self):
        text = self.rendered()
        self.assertIn("### DO-260B 2.2.4.3.4.7 Message Reception\n\n"
                      f"`{ADSB_COMPONENT}`\n"
                      "- a frame with valid parity is accepted\n\n"
                      f"`{ADSB_DEVICE}`\n"
                      "- a framed burst reaches the decoder", text)

    def test_a_skipped_case_says_why_under_its_clause(self):
        self.assertIn("### DO-260B 2.2.4.3.4 Receiver Signal Processing\n\n"
                      f"`{ADSB_DEVICE}`\n"
                      "- the receiver meets its sensitivity target\n"
                      "  > Skipped, unmeasured: no bench measurement yet", self.rendered())

    def test_a_marked_clause_says_why_after_the_cases_of_its_clause(self):
        self.assertIn("- a framed burst reaches the decoder\n\n"
                      "`test/adsb/clauses.txt`\n"
                      "- a doubtful bit is repaired\n"
                      "  > Skipped, not implemented: the radio hands up no doubtful bit", self.rendered())

    def test_a_mark_in_the_listing_becomes_a_skipped_claim(self):
        with tempfile.TemporaryDirectory() as directory:
            listing = pathlib.Path(directory, "clauses.txt")
            listing.write_text(ADSB_CLAUSES + "  - a doubtful bit is repaired\n"
                               "    not implemented: the radio hands up no doubtful bit\n",
                               encoding="utf-8")
            _, marks = conformance.do260b_clauses(listing)
        self.assertEqual(conformance.marked_cases(marks), ADSB_MARKED)

    def test_a_mark_of_no_kind_stops_the_report(self):
        with tempfile.TemporaryDirectory() as directory:
            listing = pathlib.Path(directory, "clauses.txt")
            listing.write_text(ADSB_CLAUSES + "  - a doubtful bit is repaired\n    no reason\n",
                               encoding="utf-8")
            with self.assertRaisesRegex(ValueError, r"no recognized reason: no reason"):
                conformance.do260b_clauses(listing)

    def test_a_skipped_case_cannot_disappear_by_naming_an_unlisted_clause(self):
        skipped = [(ADSB_DEVICE, "DO-260B 2.2.4.99: the receiver meets its sensitivity target",
                    "unmeasured: no bench measurement yet")]
        with self.assertRaisesRegex(ValueError, r"no clause.*DO-260B 2\.2\.4\.99"):
            self.rendered(skipped=skipped)

    def test_a_listed_clause_must_have_a_case_in_the_run(self):
        with self.assertRaisesRegex(ValueError, r"no case reads DO-260B A\.1\.7\.9\.2"):
            self.rendered(passed=ADSB_PASSED[:2])

    def test_a_malformed_listing_names_the_bad_line(self):
        with tempfile.TemporaryDirectory() as directory:
            listing = pathlib.Path(directory, "clauses.txt")
            listing.write_text(ADSB_CLAUSES + "DO-260B 2.2.4\n", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, r"clauses\.txt:5: DO-260B 2\.2\.4"):
                conformance.do260b_clauses(listing)


def parsed_run(*results):
    root = ET.Element("testsuites")
    suite = ET.SubElement(root, "testsuite")
    for name, *failures in results:
        case = ET.SubElement(suite, "testcase", classname=ADSB_DEVICE, name=name)
        for message in failures:
            ET.SubElement(case, "failure", message=message)
    return conformance.junit_cases(ET.tostring(root))


class JunitConformance(unittest.TestCase):
    def test_a_skipped_case_reports_its_reason_after_a_failing_check(self):
        normal = parsed_run(("receiver: a frame arrives",))
        no_skip = parsed_run(("receiver: a frame arrives",),
                             ("receiver: the target is met", "true", "unmeasured: bench pending"))
        self.assertEqual(conformance.classify_runs(normal, no_skip), (
            [(ADSB_DEVICE, "receiver: a frame arrives")],
            [(ADSB_DEVICE, "receiver: the target is met", "unmeasured: bench pending")],
        ))

    def test_a_duplicate_key_cannot_hide_a_skipped_case_with_the_same_name(self):
        name = "receiver: a frame arrives"
        passing = parsed_run((name,))
        duplicate = parsed_run((name,), (name, "optional: unsupported mode"))
        for run, normal, no_skip in [("normal run", duplicate, passing),
                                     ("--no-skip run", passing, duplicate)]:
            with self.subTest(run=run):
                with self.assertRaisesRegex(ValueError, f"duplicate case in {run}: {ADSB_DEVICE}: {name}"):
                    conformance.classify_runs(normal, no_skip)

    def test_a_failed_normal_run_names_each_failing_case(self):
        failing = parsed_run(("receiver: a frame arrives", "no frame"),
                             ("receiver: a frame is dated", ""))
        with self.assertRaises(ValueError) as error:
            conformance.classify_runs(failing, failing)
        self.assertIn(f"{ADSB_DEVICE}: receiver: a frame arrives: no frame", str(error.exception))
        self.assertIn(f"{ADSB_DEVICE}: receiver: a frame is dated", str(error.exception))

    def test_a_skipped_case_that_passes_is_named(self):
        no_skip = parsed_run(("receiver: a frame arrives",))
        with self.assertRaisesRegex(ValueError, r"passes with --no-skip: .*receiver: a frame arrives"):
            conformance.classify_runs([], no_skip)

    def test_a_skipped_case_without_a_recognized_reason_is_named(self):
        no_skip = parsed_run(("receiver: a frame arrives", "no frame"))
        with self.assertRaisesRegex(ValueError, r"no recognized reason: .*receiver: a frame arrives: no frame"):
            conformance.classify_runs([], no_skip)


if __name__ == "__main__":
    unittest.main()
