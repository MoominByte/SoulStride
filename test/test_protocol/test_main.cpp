// Run with: pio test -e native
#include <unity.h>

#include <cstring>

#include "broadcast.h"
#include "command.h"
#include "control.h"
#include "ftms.h"
#include "ha_mqtt.h"
#include "ota.h"
#include "rsc.h"
#include "safety.h"
#include "stride_model.h"
#include "workout.h"

using namespace soulstride;

void setUp() {}
void tearDown() {}

// ---- FTMS Treadmill Data ------------------------------------------------------

void test_speed_only() {
  // flags=0x0000 (speed present), speed=10.50 km/h -> 1050 = 0x041A
  const uint8_t p[] = {0x00, 0x00, 0x1A, 0x04};
  ftms::TreadmillData d;
  TEST_ASSERT_TRUE(ftms::parseTreadmillData(p, sizeof p, d));
  TEST_ASSERT_TRUE(d.has_speed);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.50f, d.speed_kmh);
  TEST_ASSERT_FALSE(d.has_distance);
}

void test_more_data_bit_means_no_speed() {
  // flags=0x0001 (More Data -> no speed), distance flag off
  const uint8_t p[] = {0x01, 0x00};
  ftms::TreadmillData d;
  TEST_ASSERT_TRUE(ftms::parseTreadmillData(p, sizeof p, d));
  TEST_ASSERT_FALSE(d.has_speed);
}

void test_speed_distance_incline_elapsed() {
  // flags: distance(bit2) | inclination(bit3) | elapsed(bit10) = 0x040C
  // speed 8.00 -> 800 = 0x0320
  // distance 1234 m -> 0x0004D2 (uint24)
  // incline 5.5% -> 55 = 0x0037 ; ramp 3.1 deg -> 31 = 0x001F
  // elapsed 600 s -> 0x0258
  const uint8_t p[] = {0x0C, 0x04, 0x20, 0x03, 0xD2, 0x04, 0x00,
                       0x37, 0x00, 0x1F, 0x00, 0x58, 0x02};
  ftms::TreadmillData d;
  TEST_ASSERT_TRUE(ftms::parseTreadmillData(p, sizeof p, d));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 8.0f, d.speed_kmh);
  TEST_ASSERT_EQUAL_UINT32(1234, d.distance_m);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.5f, d.incline_pct);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.1f, d.ramp_angle_deg);
  TEST_ASSERT_EQUAL_UINT16(600, d.elapsed_s);
}

void test_negative_incline() {
  // flags: inclination only; speed 3.00; incline -2.0% -> -20 = 0xFFEC
  const uint8_t p[] = {0x08, 0x00, 0x2C, 0x01, 0xEC, 0xFF, 0x00, 0x00};
  ftms::TreadmillData d;
  TEST_ASSERT_TRUE(ftms::parseTreadmillData(p, sizeof p, d));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -2.0f, d.incline_pct);
}

void test_truncated_packet() {
  // announces distance but buffer stops early
  const uint8_t p[] = {0x04, 0x00, 0x20, 0x03, 0xD2};
  ftms::TreadmillData d;
  TEST_ASSERT_FALSE(ftms::parseTreadmillData(p, sizeof p, d));
  TEST_ASSERT_TRUE(d.has_speed);
  TEST_ASSERT_FALSE(d.has_distance);
}

void test_pace_uint8_vs_uint16() {
  // flags: inst pace (bit5) = 0x0020 ; speed 6.00 ; pace 0x64 (10.0 km/min)
  const uint8_t p8[] = {0x20, 0x00, 0x58, 0x02, 0x64};
  ftms::TreadmillData d;
  TEST_ASSERT_TRUE(ftms::parseTreadmillData(p8, sizeof p8, d));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, d.pace_km_per_min);
  const uint8_t p16[] = {0x20, 0x00, 0x58, 0x02, 0x64, 0x00};
  TEST_ASSERT_TRUE(ftms::parseTreadmillData(p16, sizeof p16, d, true));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, d.pace_km_per_min);
}

void test_ranges_and_features() {
  // speed range 1.00..14.00 step 0.10
  const uint8_t sr[] = {0x64, 0x00, 0x78, 0x05, 0x0A, 0x00};
  ftms::SpeedRange s;
  TEST_ASSERT_TRUE(ftms::parseSpeedRange(sr, sizeof sr, s));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, s.min_kmh);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 14.0f, s.max_kmh);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.1f, s.step_kmh);
  // incline range 0..10.0 step 1.0
  const uint8_t ir[] = {0x00, 0x00, 0x64, 0x00, 0x0A, 0x00};
  ftms::InclineRange i;
  TEST_ASSERT_TRUE(ftms::parseInclineRange(ir, sizeof ir, i));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, i.max_pct);
  // features: machine 0x0000140C, target 0x00000003
  const uint8_t fe[] = {0x0C, 0x14, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00};
  ftms::Features f;
  TEST_ASSERT_TRUE(ftms::parseFeatures(fe, sizeof fe, f));
  TEST_ASSERT_TRUE(f.target & ftms::kTargetSpeed);
  TEST_ASSERT_TRUE(f.target & ftms::kTargetInclination);
  TEST_ASSERT_TRUE(f.machine & ftms::kFeatInclination);
}

// ---- FTMS Control Point -------------------------------------------------------

void test_control_point_encoding() {
  uint8_t b[3];
  TEST_ASSERT_EQUAL(1, ftms::encodeRequestControl(b));
  TEST_ASSERT_EQUAL_HEX8(0x00, b[0]);

  TEST_ASSERT_EQUAL(3, ftms::encodeSetTargetSpeed(b, 8.5f));  // 850 = 0x0352
  TEST_ASSERT_EQUAL_HEX8(0x02, b[0]);
  TEST_ASSERT_EQUAL_HEX8(0x52, b[1]);
  TEST_ASSERT_EQUAL_HEX8(0x03, b[2]);

  TEST_ASSERT_EQUAL(3, ftms::encodeSetTargetInclination(b, -1.5f));  // -15
  TEST_ASSERT_EQUAL_HEX8(0x03, b[0]);
  TEST_ASSERT_EQUAL_HEX8(0xF1, b[1]);
  TEST_ASSERT_EQUAL_HEX8(0xFF, b[2]);

  TEST_ASSERT_EQUAL(1, ftms::encodeStartOrResume(b));
  TEST_ASSERT_EQUAL_HEX8(0x07, b[0]);

  TEST_ASSERT_EQUAL(2, ftms::encodeStopOrPause(b, ftms::StopKind::Pause));
  TEST_ASSERT_EQUAL_HEX8(0x08, b[0]);
  TEST_ASSERT_EQUAL_HEX8(0x02, b[1]);
}

void test_control_response() {
  const uint8_t ok[] = {0x80, 0x02, 0x01};
  ftms::ControlResponse r;
  TEST_ASSERT_TRUE(ftms::parseControlResponse(ok, sizeof ok, r));
  TEST_ASSERT_TRUE(r.request == ftms::OpCode::SetTargetSpeed);
  TEST_ASSERT_TRUE(r.result == ftms::ResultCode::Success);
  const uint8_t bad[] = {0x81, 0x02, 0x01};
  TEST_ASSERT_FALSE(ftms::parseControlResponse(bad, sizeof bad, r));
}

// ---- RSC ----------------------------------------------------------------------

void test_rsc_speed_conversion() {
  // 10.8 km/h = 3.0 m/s -> 768
  TEST_ASSERT_EQUAL_UINT16(768, rsc::speedKmhToRsc(10.8f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 10.8f, rsc::rscToSpeedKmh(768));
  TEST_ASSERT_EQUAL_UINT16(0, rsc::speedKmhToRsc(-1.0f));
}

void test_rsc_measurement_full() {
  rsc::Measurement m;
  m.speed_kmh = 10.8f;  // 768 = 0x0300
  m.cadence_spm = 170;
  m.running = true;
  m.stride_m = 1.06f;      // 106 = 0x006A
  m.distance_m = 1234.5f;  // 12345 = 0x00003039
  uint8_t b[rsc::kMaxMeasurementLen];
  const size_t n = rsc::encodeMeasurement(m, b);
  TEST_ASSERT_EQUAL(10, n);
  const uint8_t exp[] = {0x07, 0x00, 0x03, 170, 0x6A, 0x00,
                         0x39, 0x30, 0x00, 0x00};
  TEST_ASSERT_EQUAL_HEX8_ARRAY(exp, b, 10);
}

void test_rsc_measurement_minimal() {
  rsc::Measurement m;
  m.speed_kmh = 0;
  m.include_stride = false;
  m.include_distance = false;
  uint8_t b[rsc::kMaxMeasurementLen];
  TEST_ASSERT_EQUAL(4, rsc::encodeMeasurement(m, b));
  TEST_ASSERT_EQUAL_HEX8(0x00, b[0]);
}

// ---- Stride model / distance -------------------------------------------------

static const CadencePoint kTable[] = {
    {3.0f, 100}, {6.0f, 120}, {7.0f, 150}, {10.0f, 165}, {14.0f, 180}};

void test_cadence_interpolation() {
  StrideModel m(kTable, 5, 7.0f);
  TEST_ASSERT_EQUAL_UINT8(0, m.cadence(0.0f));
  TEST_ASSERT_EQUAL_UINT8(100, m.cadence(1.0f));    // below table
  TEST_ASSERT_EQUAL_UINT8(110, m.cadence(4.5f));
  TEST_ASSERT_EQUAL_UINT8(165, m.cadence(10.0f));
  TEST_ASSERT_EQUAL_UINT8(180, m.cadence(20.0f));   // above table
  TEST_ASSERT_TRUE(m.running(8.0f));
  TEST_ASSERT_FALSE(m.running(5.0f));
  // 10 km/h = 166.67 m/min / 165 spm = 1.0101 m
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0101f, m.stride(10.0f));
}

void test_distance_tracker() {
  DistanceTracker t;
  t.updateFromSpeed(3.6f, 10.0f);  // 1 m/s, dt clamped to 5 s -> 5 m
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, t.meters());
  t.reset();
  t.updateFromTreadmill(100);  // anchor
  t.updateFromTreadmill(150);  // +50
  t.updateFromTreadmill(10);   // counter reset -> re-anchor, no change
  t.updateFromTreadmill(30);   // +20
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 70.0f, t.meters());
}

// ---- Safety -------------------------------------------------------------------

static const SafetyLimits kLim = {1.0f, 14.0f, 2.0f, 0.0f, 10.0f, 2.0f, 5000};

void test_safety_clamps() {
  SafetyGovernor g(kLim);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 7.0f, g.clampSpeed(12.0f, 5.0f));  // step
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 14.0f, g.clampSpeed(30.0f, 13.5f)); // cap
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, g.clampSpeed(0.0f, 2.0f));    // min
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, g.clampIncline(15.0f, 9.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, g.clampIncline(-3.0f, 1.0f));
}

void test_safety_start_and_link() {
  SafetyGovernor g(kLim);
  TEST_ASSERT_FALSE(g.startAllowed(1000));
  g.noteLocalConfirm(1000);
  TEST_ASSERT_TRUE(g.startAllowed(20000));
  TEST_ASSERT_FALSE(g.startAllowed(40000));
  TEST_ASSERT_EQUAL_UINT32(30000, g.startWindowLeftMs(1000));
  TEST_ASSERT_EQUAL_UINT32(11000, g.startWindowLeftMs(20000));
  TEST_ASSERT_EQUAL_UINT32(0, g.startWindowLeftMs(40000));
  TEST_ASSERT_FALSE(g.linkLost(0));
  g.heartbeat(1000);
  TEST_ASSERT_FALSE(g.linkLost(5000));
  TEST_ASSERT_TRUE(g.linkLost(6500));
}

// Real frames captured from the Yesoul T3S Plus during Phase 0
// (docs/recon/treadmill-data-log.jsonl). Each record is split in two notifications.
void test_yesoul_t3s_plus_frames() {
  ftms::TreadmillData d;
  // Frame 1: More Data set, distance + incline + energy + MET + elapsed.
  const uint8_t a[] = {0x8d, 0x06, 0x8e, 0x00, 0x00, 0x32, 0x00, 0x32, 0x00,
                       0x0a, 0x00, 0xff, 0xff, 0xff, 0x00, 0xcd, 0x00};
  TEST_ASSERT_TRUE(ftms::parseTreadmillData(a, sizeof a, d));
  TEST_ASSERT_FALSE(d.has_speed);
  TEST_ASSERT_EQUAL_UINT32(142, d.distance_m);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, d.incline_pct);
  TEST_ASSERT_EQUAL_UINT16(10, d.energy_total_kcal);
  TEST_ASSERT_EQUAL_UINT16(205, d.elapsed_s);
  // Frame 2: speed only, reserved bit 13 + 3 vendor bytes that must be ignored.
  const uint8_t b[] = {0x00, 0x20, 0xf4, 0x01, 0x06, 0x00, 0x00};
  TEST_ASSERT_TRUE(ftms::parseTreadmillData(b, sizeof b, d));
  TEST_ASSERT_TRUE(d.has_speed);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, d.speed_kmh);
  TEST_ASSERT_FALSE(d.has_distance);
}

// The two halves of a T3S Plus record must merge, in either order, without
// one erasing the other; a later partial only updates the fields it carries.
void test_merge_split_record() {
  const uint8_t a[] = {0x8d, 0x06, 0x8e, 0x00, 0x00, 0x32, 0x00, 0x32, 0x00,
                       0x0a, 0x00, 0xff, 0xff, 0xff, 0x00, 0xcd, 0x00};
  const uint8_t b[] = {0x00, 0x20, 0xf4, 0x01, 0x06, 0x00, 0x00};
  ftms::TreadmillData pa, pb;
  TEST_ASSERT_TRUE(ftms::parseTreadmillData(a, sizeof a, pa));
  TEST_ASSERT_TRUE(ftms::parseTreadmillData(b, sizeof b, pb));

  ftms::TreadmillData acc;
  ftms::mergeTreadmillData(acc, pa);
  ftms::mergeTreadmillData(acc, pb);
  TEST_ASSERT_TRUE(acc.has_speed);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, acc.speed_kmh);
  TEST_ASSERT_TRUE(acc.has_distance);
  TEST_ASSERT_EQUAL_UINT32(142, acc.distance_m);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, acc.incline_pct);
  TEST_ASSERT_EQUAL_UINT16(205, acc.elapsed_s);
  TEST_ASSERT_EQUAL_HEX16(0x2000, acc.flags);

  ftms::TreadmillData rev;  // opposite order gives the same record
  ftms::mergeTreadmillData(rev, pb);
  ftms::mergeTreadmillData(rev, pa);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, rev.speed_kmh);
  TEST_ASSERT_EQUAL_UINT32(142, rev.distance_m);

  // Next second: speed 6.00 km/h arrives alone, distance stays at 142 m.
  const uint8_t c[] = {0x00, 0x20, 0x58, 0x02, 0x06, 0x00, 0x00};
  ftms::TreadmillData pc;
  TEST_ASSERT_TRUE(ftms::parseTreadmillData(c, sizeof c, pc));
  ftms::mergeTreadmillData(acc, pc);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 6.0f, acc.speed_kmh);
  TEST_ASSERT_EQUAL_UINT32(142, acc.distance_m);
}

// ---- Control queue (phase 2) ----------------------------------------------------

namespace {

// Feeds the indication the treadmill would send for the command in flight.
void ack(ControlQueue& q, ftms::OpCode op, uint32_t now,
         ftms::ResultCode rc = ftms::ResultCode::Success) {
  ftms::ControlResponse r;
  r.request = op;
  r.result = rc;
  q.onResponse(r, now);
}

MachineView running(float speed, float incline = 0) {
  MachineView m;
  m.speed_kmh = speed;
  m.incline_pct = incline;
  m.belt_running = true;
  return m;
}

// Requests control and acknowledges it.
void grant(ControlQueue& q, uint8_t* b, uint32_t now) {
  q.requestPause();  // anything pending triggers Request Control
  TEST_ASSERT_EQUAL(1, q.nextWrite(now, MachineView{}, b));
  TEST_ASSERT_EQUAL_HEX8(0x00, b[0]);
  ack(q, ftms::OpCode::RequestControl, now);
  TEST_ASSERT_TRUE(q.controlGranted());
  TEST_ASSERT_EQUAL(2, q.nextWrite(now, MachineView{}, b));  // the pause
  ack(q, ftms::OpCode::StopOrPause, now);
  ControlEvent e;
  while (q.popEvent(e)) {}
}

}  // namespace

void test_control_idle_sends_nothing() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  TEST_ASSERT_EQUAL(0, q.nextWrite(0, running(5.0f), b));
}

void test_control_request_control_first() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  q.setSpeedTarget(6.0f);
  TEST_ASSERT_EQUAL(1, q.nextWrite(0, running(5.0f), b));
  TEST_ASSERT_EQUAL_HEX8(0x00, b[0]);
  TEST_ASSERT_EQUAL(0, q.nextWrite(10, running(5.0f), b));  // one in flight
  ack(q, ftms::OpCode::RequestControl, 20);
  TEST_ASSERT_EQUAL(3, q.nextWrite(30, running(5.0f), b));
  TEST_ASSERT_EQUAL_HEX8(0x02, b[0]);
  TEST_ASSERT_EQUAL_HEX8(0x58, b[1]);  // 600 = 0x0258
  TEST_ASSERT_EQUAL_HEX8(0x02, b[2]);
}

void test_control_speed_is_clamped_and_ramped() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  grant(q, b, 0);
  q.setSpeedTarget(30.0f);  // way above the 14 km/h hard limit
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 14.0f, q.speedTarget());
  uint32_t t = 1000;
  float belt = 5.0f;
  for (int i = 0; i < 20 && q.hasSpeedTarget(); ++i, t += 1000) {
    const size_t n = q.nextWrite(t, running(belt), b);
    if (n == 0) continue;
    TEST_ASSERT_EQUAL_HEX8(0x02, b[0]);
    const float sent = (b[1] | (b[2] << 8)) / 100.0f;
    TEST_ASSERT_TRUE(sent <= 14.0f + 0.001f);
    TEST_ASSERT_TRUE(sent <= belt + kLim.max_speed_step_kmh + 0.001f);
    ack(q, ftms::OpCode::SetTargetSpeed, t);
    belt = sent;  // the belt reaches it before the next tick
  }
  TEST_ASSERT_FALSE(q.hasSpeedTarget());  // reached, then cleared
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 14.0f, belt);
  TEST_ASSERT_EQUAL(0, q.nextWrite(t + 5000, running(14.0f), b));
}

void test_control_no_speed_while_belt_stopped() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  grant(q, b, 0);
  q.setSpeedTarget(8.0f);
  TEST_ASSERT_EQUAL(0, q.nextWrite(5000, MachineView{}, b));  // stopped
  TEST_ASSERT_FALSE(q.hasSpeedTarget());                      // dropped
}

void test_control_start_needs_local_confirm() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  TEST_ASSERT_FALSE(q.requestStart(1000));
  TEST_ASSERT_EQUAL(0, q.nextWrite(1000, MachineView{}, b));
  g.noteLocalConfirm(2000);
  TEST_ASSERT_TRUE(q.requestStart(3000));
  TEST_ASSERT_EQUAL(1, q.nextWrite(3000, MachineView{}, b));
  TEST_ASSERT_EQUAL_HEX8(0x00, b[0]);  // Request Control first
  ack(q, ftms::OpCode::RequestControl, 3100);
  TEST_ASSERT_EQUAL(1, q.nextWrite(3200, MachineView{}, b));
  TEST_ASSERT_EQUAL_HEX8(0x07, b[0]);
}

void test_control_start_expires_while_queued() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  g.noteLocalConfirm(0);
  TEST_ASSERT_TRUE(q.requestStart(1000));
  TEST_ASSERT_EQUAL(1, q.nextWrite(1000, MachineView{}, b));  // Request Ctl
  ack(q, ftms::OpCode::RequestControl, 1000);
  TEST_ASSERT_EQUAL(0, q.nextWrite(40000, MachineView{}, b));  // window gone
  ControlEvent e;
  bool refused = false;
  while (q.popEvent(e))
    if (e.op == ControlOp::Start && e.outcome == ControlOutcome::Refused)
      refused = true;
  TEST_ASSERT_TRUE(refused);
}

void test_control_pause_preempts_everything() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  grant(q, b, 0);
  g.noteLocalConfirm(0);
  q.setSpeedTarget(9.0f);
  q.setInclineTarget(3.0f);
  q.requestPause();
  TEST_ASSERT_FALSE(q.requestStart(100));  // no start while halting
  TEST_ASSERT_EQUAL(2, q.nextWrite(100, running(8.0f), b));
  TEST_ASSERT_EQUAL_HEX8(0x08, b[0]);
  TEST_ASSERT_EQUAL_HEX8(0x02, b[1]);
  ack(q, ftms::OpCode::StopOrPause, 200);
  TEST_ASSERT_FALSE(q.hasSpeedTarget());   // pause drops the targets
  TEST_ASSERT_FALSE(q.hasInclineTarget());
  TEST_ASSERT_EQUAL(0, q.nextWrite(5000, running(8.0f), b));
}

void test_control_stop_supersedes_pause() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  grant(q, b, 0);
  q.requestPause();
  q.requestStop();
  TEST_ASSERT_EQUAL(2, q.nextWrite(100, running(8.0f), b));
  TEST_ASSERT_EQUAL_HEX8(0x01, b[1]);  // Stop
  ack(q, ftms::OpCode::StopOrPause, 200);
  TEST_ASSERT_EQUAL(0, q.nextWrite(300, running(8.0f), b));
}

void test_control_halt_retried_on_timeout() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  grant(q, b, 0);
  q.requestPause();
  uint32_t t = 1000;
  int sent = 0;
  for (int i = 0; i < 10; ++i, t += ControlQueue::kResponseTimeoutMs) {
    if (q.nextWrite(t, running(8.0f), b) == 2) ++sent;
    q.poll(t + ControlQueue::kResponseTimeoutMs);  // never answered
  }
  TEST_ASSERT_EQUAL(ControlQueue::kMaxHaltAttempts, sent);
  TEST_ASSERT_FALSE(q.inFlight());
}

void test_control_not_permitted_requests_again() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  grant(q, b, 0);
  q.requestPause();
  TEST_ASSERT_EQUAL(2, q.nextWrite(100, running(8.0f), b));
  ack(q, ftms::OpCode::StopOrPause, 150, ftms::ResultCode::ControlNotPermitted);
  TEST_ASSERT_FALSE(q.controlGranted());
  TEST_ASSERT_EQUAL(1, q.nextWrite(200, running(8.0f), b));  // ask again
  TEST_ASSERT_EQUAL_HEX8(0x00, b[0]);
  ack(q, ftms::OpCode::RequestControl, 250);
  TEST_ASSERT_EQUAL(2, q.nextWrite(300, running(8.0f), b));  // pause retried
  TEST_ASSERT_EQUAL_HEX8(0x08, b[0]);
}

void test_control_refused_drops_everything() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  q.setSpeedTarget(8.0f);
  q.requestPause();
  TEST_ASSERT_EQUAL(1, q.nextWrite(0, running(6.0f), b));
  ack(q, ftms::OpCode::RequestControl, 10,
      ftms::ResultCode::ControlNotPermitted);
  TEST_ASSERT_FALSE(q.controlGranted());
  TEST_ASSERT_FALSE(q.haltPending());
  TEST_ASSERT_FALSE(q.hasSpeedTarget());
  TEST_ASSERT_EQUAL(0, q.nextWrite(5000, running(6.0f), b));
}

void test_control_incline_rounded_and_clamped() {
  SafetyGovernor g(kLim);
  ControlQueue q(g, 0.1f, 1.0f);
  uint8_t b[ControlQueue::kMaxWriteLen];
  q.setInclineTarget(4.6f);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, q.inclineTarget());
  q.setInclineTarget(25.0f);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, q.inclineTarget());
  q.setInclineTarget(-3.0f);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, q.inclineTarget());
  grant(q, b, 0);
  q.setInclineTarget(7.0f);  // belt at 2 %: step limit 2 -> 4 %
  TEST_ASSERT_EQUAL(3, q.nextWrite(1000, running(6.0f, 2.0f), b));
  TEST_ASSERT_EQUAL_HEX8(0x03, b[0]);
  TEST_ASSERT_EQUAL(40, b[1] | (b[2] << 8));  // 4.0 % -> 40
}

void test_control_stale_response_ignored() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  q.requestPause();
  TEST_ASSERT_EQUAL(1, q.nextWrite(0, MachineView{}, b));
  ack(q, ftms::OpCode::SetTargetSpeed, 10);  // not what is in flight
  TEST_ASSERT_TRUE(q.inFlight());
  TEST_ASSERT_FALSE(q.controlGranted());
}

void test_control_reset_on_link_loss() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  grant(q, b, 0);
  q.setSpeedTarget(9.0f);
  TEST_ASSERT_EQUAL(3, q.nextWrite(1000, running(8.0f), b));
  q.reset();
  TEST_ASSERT_FALSE(q.controlGranted());
  TEST_ASSERT_FALSE(q.inFlight());
  TEST_ASSERT_FALSE(q.hasSpeedTarget());
  TEST_ASSERT_EQUAL(0, q.nextWrite(2000, running(8.0f), b));
}

void test_control_belt_stop_drops_targets() {
  SafetyGovernor g(kLim);
  ControlQueue q(g);
  uint8_t b[ControlQueue::kMaxWriteLen];
  grant(q, b, 0);
  q.setSpeedTarget(12.0f);
  TEST_ASSERT_EQUAL(3, q.nextWrite(1000, running(6.0f), b));
  ack(q, ftms::OpCode::SetTargetSpeed, 1100);
  TEST_ASSERT_TRUE(q.hasSpeedTarget());       // 12 not reached yet
  q.nextWrite(2000, MachineView{}, b);        // belt stopped at the console
  TEST_ASSERT_FALSE(q.hasSpeedTarget());
  // A target asked while paused must not be applied after a later Start
  // (seen on the T3S Plus: pause, "speed 8", BOOT + start -> ramped to 8).
  g.noteLocalConfirm(3000);
  q.setSpeedTarget(8.0f);
  q.nextWrite(3000, MachineView{}, b);
  TEST_ASSERT_FALSE(q.hasSpeedTarget());
  TEST_ASSERT_TRUE(q.requestStart(3100));
  TEST_ASSERT_EQUAL(1, q.nextWrite(3100, MachineView{}, b));  // Start
  TEST_ASSERT_EQUAL_HEX8(0x07, b[0]);
  ack(q, ftms::OpCode::StartOrResume, 3200);
  TEST_ASSERT_EQUAL(0, q.nextWrite(5000, running(1.0f), b));  // no ramp
}

// ---- Text commands + mailbox (phase 2) ---------------------------------------

void test_command_parse() {
  Command c = parseCommand("speed 8.5");
  TEST_ASSERT_TRUE(c.kind == CommandKind::Speed);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 8.5f, c.value);
  c = parseCommand("  incline   2  ");
  TEST_ASSERT_TRUE(c.kind == CommandKind::Incline);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 2.0f, c.value);
  TEST_ASSERT_TRUE(parseCommand("start").kind == CommandKind::Start);
  TEST_ASSERT_TRUE(parseCommand("pause\r").kind == CommandKind::Pause);
  TEST_ASSERT_TRUE(parseCommand("stop").kind == CommandKind::Stop);
  TEST_ASSERT_TRUE(parseCommand("hb").kind == CommandKind::Heartbeat);
  TEST_ASSERT_TRUE(parseCommand("status").kind == CommandKind::Status);
  TEST_ASSERT_TRUE(parseCommand("help").kind == CommandKind::Help);
  TEST_ASSERT_TRUE(parseCommand("wstart").kind == CommandKind::WorkoutStart);
  TEST_ASSERT_TRUE(parseCommand("wpause").kind == CommandKind::WorkoutPause);
  TEST_ASSERT_TRUE(parseCommand("wresume").kind == CommandKind::WorkoutResume);
  TEST_ASSERT_TRUE(parseCommand("wstop").kind == CommandKind::WorkoutStop);
}

void test_command_parse_rejects() {
  TEST_ASSERT_TRUE(parseCommand("").kind == CommandKind::Unknown);
  TEST_ASSERT_TRUE(parseCommand(nullptr).kind == CommandKind::Unknown);
  TEST_ASSERT_TRUE(parseCommand("speed").kind == CommandKind::Unknown);
  TEST_ASSERT_TRUE(parseCommand("speed abc").kind == CommandKind::Unknown);
  TEST_ASSERT_TRUE(parseCommand("speed 8x").kind == CommandKind::Unknown);
  TEST_ASSERT_TRUE(parseCommand("speed nan").kind == CommandKind::Unknown);
  TEST_ASSERT_TRUE(parseCommand("speed inf").kind == CommandKind::Unknown);
  TEST_ASSERT_TRUE(parseCommand("speed5").kind == CommandKind::Unknown);
  TEST_ASSERT_TRUE(parseCommand("start now").kind == CommandKind::Unknown);
  TEST_ASSERT_TRUE(parseCommand("START").kind == CommandKind::Unknown);
  TEST_ASSERT_TRUE(parseCommand("include 0").kind == CommandKind::Unknown);
}

void test_mailbox_fifo_and_full() {
  SpscMailbox<int, 4> m;  // holds 3
  int v = 0;
  TEST_ASSERT_FALSE(m.pop(v));
  TEST_ASSERT_TRUE(m.push(1));
  TEST_ASSERT_TRUE(m.push(2));
  TEST_ASSERT_TRUE(m.push(3));
  TEST_ASSERT_FALSE(m.push(4));  // full: dropped, never overwrites
  TEST_ASSERT_TRUE(m.pop(v));
  TEST_ASSERT_EQUAL(1, v);
  TEST_ASSERT_TRUE(m.push(5));   // wraps
  TEST_ASSERT_TRUE(m.pop(v));
  TEST_ASSERT_EQUAL(2, v);
  TEST_ASSERT_TRUE(m.pop(v));
  TEST_ASSERT_EQUAL(3, v);
  TEST_ASSERT_TRUE(m.pop(v));
  TEST_ASSERT_EQUAL(5, v);
  TEST_ASSERT_FALSE(m.pop(v));
}

// ---- Workout player (phase 2) -----------------------------------------------------

static const WorkoutStep kIntervals[] = {
    {60, 6.0f, 1.0f}, {30, 10.0f, 1.0f}, {90, 7.0f, 3.0f}};

void test_workout_load_validation() {
  WorkoutPlayer p;
  TEST_ASSERT_FALSE(p.load(kIntervals, 0));
  const WorkoutStep bad[] = {{60, 6.0f, 0.0f}, {0, 8.0f, 0.0f}};
  TEST_ASSERT_FALSE(p.load(bad, 2));
  TEST_ASSERT_TRUE(p.state() == WorkoutPlayer::State::Empty);
  WorkoutStep many[WorkoutPlayer::kMaxSteps + 1];
  for (auto& s : many) s.duration_s = 10;
  TEST_ASSERT_FALSE(p.load(many, WorkoutPlayer::kMaxSteps + 1));
  TEST_ASSERT_TRUE(p.load(kIntervals, 3));
  TEST_ASSERT_TRUE(p.state() == WorkoutPlayer::State::Ready);
}

void test_workout_steps_and_finish() {
  WorkoutPlayer p;
  TEST_ASSERT_TRUE(p.load(kIntervals, 3));
  WorkoutStep s;
  TEST_ASSERT_FALSE(p.tick(0, s));  // not started
  p.start(1000);
  TEST_ASSERT_TRUE(p.tick(1000, s));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 6.0f, s.speed_kmh);
  TEST_ASSERT_FALSE(p.tick(30000, s));  // same step, no new event
  TEST_ASSERT_EQUAL_UINT32(31, p.remainingInStepS(30000));
  TEST_ASSERT_TRUE(p.tick(61000, s));   // step 1 at t = 60 s
  TEST_ASSERT_EQUAL(1, p.stepIndex());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, s.speed_kmh);
  TEST_ASSERT_TRUE(p.tick(91000, s));   // step 2 at t = 90 s
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.0f, s.incline_pct);
  TEST_ASSERT_FALSE(p.tick(181000, s)); // 180 s: done
  TEST_ASSERT_TRUE(p.state() == WorkoutPlayer::State::Finished);
}

void test_workout_pause_freezes_clock() {
  WorkoutPlayer p;
  TEST_ASSERT_TRUE(p.load(kIntervals, 3));
  WorkoutStep s;
  p.start(0);
  TEST_ASSERT_TRUE(p.tick(0, s));
  p.pause(50000);                       // 10 s left in step 0
  TEST_ASSERT_FALSE(p.tick(500000, s));
  TEST_ASSERT_EQUAL_UINT32(10, p.remainingInStepS(500000));
  p.resume(500000);
  TEST_ASSERT_FALSE(p.tick(509000, s));
  TEST_ASSERT_TRUE(p.tick(510000, s));  // step 1 exactly 10 s after resume
  TEST_ASSERT_EQUAL(1, p.stepIndex());
}

void test_workout_late_tick_skips_elapsed_steps() {
  WorkoutPlayer p;
  TEST_ASSERT_TRUE(p.load(kIntervals, 3));
  WorkoutStep s;
  p.start(0);
  TEST_ASSERT_TRUE(p.tick(0, s));
  TEST_ASSERT_TRUE(p.tick(100000, s));  // 100 s: steps 0 and 1 elapsed
  TEST_ASSERT_EQUAL(2, p.stepIndex());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 7.0f, s.speed_kmh);
}

// ---- FTMS proxy (phase 3) -----------------------------------------------------------

void test_encode_treadmill_data_roundtrip() {
  ftms::TreadmillData d;
  d.has_speed = true;     d.speed_kmh = 9.6f;
  d.has_distance = true;  d.distance_m = 2009;
  d.has_incline = true;   d.incline_pct = 5.0f; d.ramp_angle_deg = 5.0f;
  d.has_energy = true;    d.energy_total_kcal = 133; d.energy_per_hour_kcal = 0xFFFF;
                          d.energy_per_min_kcal = 0xFF;
  d.has_elapsed = true;   d.elapsed_s = 765;
  uint8_t b[ftms::kTreadmillDataMax];
  const size_t n = ftms::encodeTreadmillData(d, b);
  TEST_ASSERT_EQUAL(ftms::kTreadmillDataMax, n);
  TEST_ASSERT_EQUAL_HEX8(0x00, b[0] & 0x01);  // speed present
  ftms::TreadmillData r;
  TEST_ASSERT_TRUE(ftms::parseTreadmillData(b, n, r));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 9.6f, r.speed_kmh);
  TEST_ASSERT_EQUAL_UINT32(2009, r.distance_m);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, r.incline_pct);
  TEST_ASSERT_EQUAL_UINT16(133, r.energy_total_kcal);
  TEST_ASSERT_EQUAL_UINT16(765, r.elapsed_s);
}

void test_encode_treadmill_data_minimal() {
  ftms::TreadmillData d;  // nothing known yet: speed 0 only
  uint8_t b[ftms::kTreadmillDataMax];
  TEST_ASSERT_EQUAL(4, ftms::encodeTreadmillData(d, b));
  ftms::TreadmillData r;
  TEST_ASSERT_TRUE(ftms::parseTreadmillData(b, 4, r));
  TEST_ASSERT_TRUE(r.has_speed);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, r.speed_kmh);
}

void test_parse_control_request() {
  ftms::ControlRequest q;
  bool bad = false;
  const uint8_t spd[] = {0x02, 0x52, 0x03};  // 8.50 km/h
  TEST_ASSERT_TRUE(ftms::parseControlRequest(spd, 3, q, bad));
  TEST_ASSERT_FALSE(bad);
  TEST_ASSERT_TRUE(q.op == ftms::OpCode::SetTargetSpeed);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 8.5f, q.value);
  const uint8_t inc[] = {0x03, 0xF1, 0xFF};  // -1.5 %
  TEST_ASSERT_TRUE(ftms::parseControlRequest(inc, 3, q, bad));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -1.5f, q.value);
  const uint8_t pause[] = {0x08, 0x02};
  TEST_ASSERT_TRUE(ftms::parseControlRequest(pause, 2, q, bad));
  TEST_ASSERT_TRUE(q.stop == ftms::StopKind::Pause);
  const uint8_t short_spd[] = {0x02, 0x52};
  TEST_ASSERT_TRUE(ftms::parseControlRequest(short_spd, 2, q, bad));
  TEST_ASSERT_TRUE(bad);
  const uint8_t bad_stop[] = {0x08, 0x07};
  TEST_ASSERT_TRUE(ftms::parseControlRequest(bad_stop, 2, q, bad));
  TEST_ASSERT_TRUE(bad);
  const uint8_t unknown[] = {0x11, 0x00};
  TEST_ASSERT_TRUE(ftms::parseControlRequest(unknown, 2, q, bad));
  TEST_ASSERT_FALSE(bad);
  TEST_ASSERT_EQUAL_HEX8(0x11, uint8_t(q.op));
  TEST_ASSERT_FALSE(ftms::parseControlRequest(unknown, 0, q, bad));
  uint8_t r[3];
  TEST_ASSERT_EQUAL(3, ftms::encodeControlResponse(r, 0x02, ftms::ResultCode::Success));
  TEST_ASSERT_EQUAL_HEX8(0x80, r[0]);
  TEST_ASSERT_EQUAL_HEX8(0x02, r[1]);
  TEST_ASSERT_EQUAL_HEX8(0x01, r[2]);
}

// ---- Workout parsing + session ----------------------------------------------------

void test_workout_parse_ok() {
  WorkoutStep s[8];
  size_t n = 0, bad = 0;
  TEST_ASSERT_TRUE(parseWorkout("5:00 6 0; 1:00 10,5 1.5\n90 6 0\n\n", kLim,
                                s, 8, n, bad) == WorkoutParse::Ok);
  TEST_ASSERT_EQUAL(3, n);
  TEST_ASSERT_EQUAL_UINT16(300, s[0].duration_s);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.5f, s[1].speed_kmh);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.5f, s[1].incline_pct);
  TEST_ASSERT_EQUAL_UINT16(90, s[2].duration_s);
}

void test_workout_parse_errors() {
  WorkoutStep s[2];
  size_t n = 0, bad = 0;
  TEST_ASSERT_TRUE(parseWorkout("", kLim, s, 2, n, bad) == WorkoutParse::Empty);
  TEST_ASSERT_TRUE(parseWorkout(" ; \n", kLim, s, 2, n, bad) == WorkoutParse::Empty);
  TEST_ASSERT_TRUE(parseWorkout("60 6 0;60 20 0", kLim, s, 2, n, bad) ==
                   WorkoutParse::BadLine);  // 20 km/h > 14
  TEST_ASSERT_EQUAL(2, bad);
  TEST_ASSERT_TRUE(parseWorkout("60 6 11", kLim, s, 2, n, bad) == WorkoutParse::BadLine);
  TEST_ASSERT_TRUE(parseWorkout("60 0.5 0", kLim, s, 2, n, bad) == WorkoutParse::BadLine);
  TEST_ASSERT_TRUE(parseWorkout("0 6 0", kLim, s, 2, n, bad) == WorkoutParse::BadLine);
  TEST_ASSERT_TRUE(parseWorkout("1:75 6 0", kLim, s, 2, n, bad) == WorkoutParse::BadLine);
  TEST_ASSERT_TRUE(parseWorkout("100:00 6 0", kLim, s, 2, n, bad) == WorkoutParse::BadLine);
  TEST_ASSERT_TRUE(parseWorkout("60 6", kLim, s, 2, n, bad) == WorkoutParse::BadLine);
  TEST_ASSERT_TRUE(parseWorkout("60 6 0 9", kLim, s, 2, n, bad) == WorkoutParse::BadLine);
  TEST_ASSERT_TRUE(parseWorkout("60 six 0", kLim, s, 2, n, bad) == WorkoutParse::BadLine);
  TEST_ASSERT_TRUE(parseWorkout("60 6 0;60 6 0;60 6 0", kLim, s, 2, n, bad) ==
                   WorkoutParse::TooManySteps);
}

void test_session_never_starts_belt() {
  static const WorkoutStep st[] = {{60, 8.0f, 1.0f}, {60, 6.0f, 0.0f}};
  WorkoutSession w;
  TEST_ASSERT_TRUE(w.start(0, true) == WorkoutSession::Result::NotLoaded);
  TEST_ASSERT_TRUE(w.load(st, 2) == WorkoutSession::Result::Ok);
  TEST_ASSERT_TRUE(w.start(0, false) == WorkoutSession::Result::BeltStopped);
  TEST_ASSERT_FALSE(w.active());
  TEST_ASSERT_TRUE(w.start(1000, true) == WorkoutSession::Result::Ok);
  WorkoutStep a;
  WorkoutSession::Notice no;
  TEST_ASSERT_TRUE(w.tick(1000, true, a, no));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 8.0f, a.speed_kmh);
  TEST_ASSERT_TRUE(w.load(st, 2) == WorkoutSession::Result::Busy);
}

void test_session_belt_stop_pauses_until_explicit_resume() {
  static const WorkoutStep st[] = {{60, 8.0f, 1.0f}, {60, 6.0f, 0.0f}};
  WorkoutSession w;
  w.load(st, 2);
  w.start(0, true);
  WorkoutStep a;
  WorkoutSession::Notice no;
  TEST_ASSERT_TRUE(w.tick(0, true, a, no));
  TEST_ASSERT_FALSE(w.tick(30000, false, a, no));  // belt stopped (pause)
  TEST_ASSERT_TRUE(no == WorkoutSession::Notice::PausedBeltStopped);
  TEST_ASSERT_TRUE(w.player().state() == WorkoutPlayer::State::Paused);
  // Belt restarted (BOOT + Start): nothing is applied without resume().
  TEST_ASSERT_FALSE(w.tick(90000, true, a, no));
  TEST_ASSERT_TRUE(w.resume(90000, false) == WorkoutSession::Result::BeltStopped);
  TEST_ASSERT_TRUE(w.resume(100000, true) == WorkoutSession::Result::Ok);
  TEST_ASSERT_TRUE(w.tick(100000, true, a, no));  // current step re-applied
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 8.0f, a.speed_kmh);
  TEST_ASSERT_EQUAL_UINT32(30, w.player().remainingInStepS(100000));  // clock frozen
  TEST_ASSERT_FALSE(w.tick(110000, true, a, no));
  TEST_ASSERT_TRUE(w.tick(130000, true, a, no));  // next step
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 6.0f, a.speed_kmh);
  TEST_ASSERT_FALSE(w.tick(190000, true, a, no));
  TEST_ASSERT_TRUE(no == WorkoutSession::Notice::Finished);
}

// ---- broadcast (phase 4) ----------------------------------------------------

void test_broadcast_incline_tenths() {
  TEST_ASSERT_EQUAL_INT16(25, broadcast::inclineTenths(true, 2.5f));
  TEST_ASSERT_EQUAL_INT16(0, broadcast::inclineTenths(true, 0.04f));
  TEST_ASSERT_EQUAL_INT16(100, broadcast::inclineTenths(true, 9.96f));
  TEST_ASSERT_EQUAL_INT16(-15, broadcast::inclineTenths(true, -1.5f));
  TEST_ASSERT_EQUAL_INT16(1000, broadcast::inclineTenths(true, 250.0f));
  TEST_ASSERT_EQUAL_INT16(broadcast::kInclineUnavailable,
                          broadcast::inclineTenths(false, 3.0f));
}

void test_broadcast_adv_footpod_and_proxy_fit() {
  uint8_t buf[broadcast::kMaxAdvLen];
  const uint16_t one[] = {0x1814};
  broadcast::AdvFields f;
  f.uuids16 = one;
  f.uuid_count = 1;
  f.appearance = 0x0441;
  f.name = "SoulStride";
  f.incline_tenths = 35;
  const uint8_t want[] = {2, 0x01, 0x06,  3, 0x03, 0x14, 0x18,
                          3, 0x19, 0x41, 0x04,
                          11, 0x09, 'S', 'o', 'u', 'l', 'S', 't', 'r', 'i', 'd', 'e',
                          5, 0xFF, 0xFF, 0xFF, 35, 0};
  TEST_ASSERT_EQUAL_size_t(sizeof want, broadcast::buildAdvertisement(f, buf));
  TEST_ASSERT_EQUAL_UINT8_ARRAY(want, buf, sizeof want);

  // With the FTMS proxy (two UUIDs) it still fits, at exactly 31 bytes.
  const uint16_t two[] = {0x1814, 0x1826};
  f.uuids16 = two;
  f.uuid_count = 2;
  f.incline_tenths = broadcast::kInclineUnavailable;
  const size_t n = broadcast::buildAdvertisement(f, buf);
  TEST_ASSERT_EQUAL_size_t(31, n);
  TEST_ASSERT_EQUAL_UINT8(0xFF, buf[n - 2]);
  TEST_ASSERT_EQUAL_UINT8(0x7F, buf[n - 1]);
}

void test_broadcast_adv_too_long_is_refused() {
  uint8_t buf[broadcast::kMaxAdvLen];
  const uint16_t two[] = {0x1814, 0x1826};
  broadcast::AdvFields f;
  f.uuids16 = two;
  f.uuid_count = 2;
  f.name = "SoulStride-X";  // 2 bytes too many with two UUIDs
  TEST_ASSERT_EQUAL_size_t(0, broadcast::buildAdvertisement(f, buf));
}

void test_broadcast_beacon_and_random_address() {
  uint8_t buf[broadcast::kBeaconLen];
  TEST_ASSERT_EQUAL_size_t(broadcast::kBeaconLen, broadcast::buildBeacon(-20, buf));
  const uint8_t want[] = {5, 0xFF, 0xFF, 0xFF, 0xEC, 0xFF};  // -2.0 %
  TEST_ASSERT_EQUAL_UINT8_ARRAY(want, buf, sizeof want);

  const uint8_t pub[6] = {0xF6, 0x92, 0x7F, 0xE0, 0x88, 0x98};
  uint8_t a[6], b[6];
  broadcast::randomStaticFrom(pub, a);
  broadcast::randomStaticFrom(pub, b);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(a, b, 6);           // stable
  TEST_ASSERT_EQUAL_UINT8(0xC0, a[5] & 0xC0);       // random static
  TEST_ASSERT_FALSE(a[0] == pub[0] && a[1] == pub[1]);  // differs
}

// ---- OTA policy ----------------------------------------------------------------
void test_ota_needs_boot_and_stopped_belt() {
  OtaPolicy p;
  TEST_ASSERT_EQUAL(int(OtaRefusal::NoLocalConfirm), int(p.canBegin(1000, false)));
  p.noteLocalConfirm(1000);
  TEST_ASSERT_EQUAL(int(OtaRefusal::BeltRunning), int(p.canBegin(2000, true)));
  TEST_ASSERT_EQUAL(int(OtaRefusal::None), int(p.canBegin(2000, false)));
  // Window expires after 60 s.
  TEST_ASSERT_EQUAL(int(OtaRefusal::None), int(p.canBegin(1000 + 60000, false)));
  TEST_ASSERT_EQUAL(int(OtaRefusal::NoLocalConfirm), int(p.canBegin(1000 + 60001, false)));
  TEST_ASSERT_NULL(otaRefusalText(OtaRefusal::None));
  TEST_ASSERT_NOT_NULL(otaRefusalText(OtaRefusal::BeltRunning));
}

void test_ota_one_boot_one_upload() {
  OtaPolicy p;
  p.noteLocalConfirm(0);
  p.begun(100);
  TEST_ASSERT_TRUE(p.startBlocked());
  TEST_ASSERT_EQUAL(int(OtaRefusal::Busy), int(p.canBegin(200, false)));
  p.finished(5000, false);  // failed upload
  TEST_ASSERT_FALSE(p.startBlocked());
  TEST_ASSERT_EQUAL(int(OtaRefusal::NoLocalConfirm), int(p.canBegin(5100, false)));
  TEST_ASSERT_FALSE(p.shouldReboot(10000, false));
}

void test_ota_reboot_waits_for_delay_and_stopped_belt() {
  OtaPolicy p;
  p.noteLocalConfirm(0);
  p.begun(0);
  p.finished(10000, true);
  TEST_ASSERT_TRUE(p.startBlocked());
  TEST_ASSERT_FALSE(p.shouldReboot(10000 + OtaPolicy::kRebootDelayMs - 1, false));
  TEST_ASSERT_FALSE(p.shouldReboot(20000, true));  // belt started meanwhile
  TEST_ASSERT_TRUE(p.shouldReboot(20000, false));
}

void test_ota_stalled_upload_times_out() {
  OtaPolicy p;
  p.noteLocalConfirm(0);
  p.begun(1000);
  p.tick(1000 + OtaPolicy::kUploadTimeoutMs);
  TEST_ASSERT_EQUAL(int(OtaPolicy::State::Uploading), int(p.state()));
  p.tick(1000 + OtaPolicy::kUploadTimeoutMs + 1);
  TEST_ASSERT_EQUAL(int(OtaPolicy::State::Idle), int(p.state()));
  p.finished(400000, true);  // late completion after timeout is ignored
  TEST_ASSERT_FALSE(p.shouldReboot(500000, false));
}

void test_rollback_check() {
  RollbackCheck rc;
  using V = RollbackCheck::Verdict;
  TEST_ASSERT_EQUAL(int(V::Wait), int(rc.check(1000, true)));
  TEST_ASSERT_EQUAL(int(V::MarkValid), int(rc.check(RollbackCheck::kHealthyAfterMs, true)));
  TEST_ASSERT_EQUAL(int(V::Wait), int(rc.check(RollbackCheck::kHealthyAfterMs, false)));
  TEST_ASSERT_EQUAL(int(V::RollBack), int(rc.check(RollbackCheck::kGiveUpAfterMs, false)));
}

// ---- Home Assistant MQTT ------------------------------------------------------
const ha::DeviceInfo kDev = {"soulstride_a1b2c3", "SoulStride", "0.3.0", "soulstride"};

void test_ha_discovery_topics_and_payload() {
  char t[96], p[768];
  TEST_ASSERT_GREATER_THAN(0, ha::discoveryTopic(ha::Entity::Speed, kDev, t, sizeof t));
  TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/soulstride_a1b2c3/speed/config", t);
  TEST_ASSERT_GREATER_THAN(0, ha::discoveryTopic(ha::Entity::Running, kDev, t, sizeof t));
  TEST_ASSERT_EQUAL_STRING("homeassistant/binary_sensor/soulstride_a1b2c3/running/config", t);
  for (size_t i = 0; i < ha::kEntityCount; ++i)
    TEST_ASSERT_GREATER_THAN(0, ha::discoveryPayload(ha::Entity(i), kDev, p, sizeof p));
  ha::discoveryPayload(ha::Entity::Speed, kDev, p, sizeof p);
  TEST_ASSERT_NOT_NULL(std::strstr(p, "\"unique_id\":\"soulstride_a1b2c3_speed\""));
  TEST_ASSERT_NOT_NULL(std::strstr(p, "\"state_topic\":\"soulstride/state\""));
  TEST_ASSERT_NOT_NULL(std::strstr(p, "\"unit_of_measurement\":\"km/h\""));
  TEST_ASSERT_NOT_NULL(std::strstr(p, "\"availability_topic\":\"soulstride/status\""));
  TEST_ASSERT_NOT_NULL(std::strstr(p, "\"sw_version\":\"0.3.0\""));
  ha::discoveryPayload(ha::Entity::Running, kDev, p, sizeof p);
  TEST_ASSERT_NULL(std::strstr(p, "unit_of_measurement"));
  TEST_ASSERT_NOT_NULL(std::strstr(p, "\"device_class\":\"running\""));
  TEST_ASSERT_EQUAL(0, ha::discoveryTopic(ha::Entity::Count, kDev, t, sizeof t));
}

void test_ha_too_small_buffer_writes_nothing_usable() {
  char p[64];
  TEST_ASSERT_EQUAL(0, ha::discoveryPayload(ha::Entity::Speed, kDev, p, sizeof p));
  ha::Snapshot s;
  char tiny[10];
  TEST_ASSERT_EQUAL(0, ha::statePayload(s, tiny, sizeof tiny));
}

void test_ha_state_payload() {
  ha::Snapshot s;
  s.treadmill = true; s.running = true; s.speed_kmh = 8.5f; s.incline_pct = 2.0f;
  s.distance_m = 1234; s.elapsed_s = 600;
  char p[160];
  TEST_ASSERT_GREATER_THAN(0, ha::statePayload(s, p, sizeof p));
  TEST_ASSERT_EQUAL_STRING(
      "{\"spd\":8.50,\"inc\":2.0,\"dist\":1234,\"el\":600,\"run\":\"ON\",\"tm\":\"ON\",\"watch\":\"OFF\"}", p);
}

void test_ha_pacer() {
  ha::PublishPacer pc;
  ha::Snapshot s;
  TEST_ASSERT_TRUE(pc.due(0, s));  // first publish
  pc.published(0, s);
  TEST_ASSERT_FALSE(pc.due(29999, s));  // idle: every 30 s
  TEST_ASSERT_TRUE(pc.due(30000, s));
  s.treadmill = true;
  TEST_ASSERT_TRUE(pc.due(100, s));  // flag flip: at once
  pc.published(100, s);
  s.running = true; s.speed_kmh = 6.0f;
  TEST_ASSERT_TRUE(pc.due(200, s));
  pc.published(200, s);
  TEST_ASSERT_FALSE(pc.due(1199, s));  // running: every second
  TEST_ASSERT_TRUE(pc.due(1200, s));
  s.speed_kmh = 6.1f;
  TEST_ASSERT_TRUE(pc.due(300, s));  // speed change: at once
  pc.published(300, s);
  pc.reset();
  TEST_ASSERT_TRUE(pc.due(301, s));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_speed_only);
  RUN_TEST(test_more_data_bit_means_no_speed);
  RUN_TEST(test_speed_distance_incline_elapsed);
  RUN_TEST(test_negative_incline);
  RUN_TEST(test_truncated_packet);
  RUN_TEST(test_pace_uint8_vs_uint16);
  RUN_TEST(test_ranges_and_features);
  RUN_TEST(test_control_point_encoding);
  RUN_TEST(test_control_response);
  RUN_TEST(test_rsc_speed_conversion);
  RUN_TEST(test_rsc_measurement_full);
  RUN_TEST(test_rsc_measurement_minimal);
  RUN_TEST(test_cadence_interpolation);
  RUN_TEST(test_distance_tracker);
  RUN_TEST(test_safety_clamps);
  RUN_TEST(test_safety_start_and_link);
  RUN_TEST(test_yesoul_t3s_plus_frames);
  RUN_TEST(test_merge_split_record);
  RUN_TEST(test_control_idle_sends_nothing);
  RUN_TEST(test_control_request_control_first);
  RUN_TEST(test_control_speed_is_clamped_and_ramped);
  RUN_TEST(test_control_no_speed_while_belt_stopped);
  RUN_TEST(test_control_start_needs_local_confirm);
  RUN_TEST(test_control_start_expires_while_queued);
  RUN_TEST(test_control_pause_preempts_everything);
  RUN_TEST(test_control_stop_supersedes_pause);
  RUN_TEST(test_control_halt_retried_on_timeout);
  RUN_TEST(test_control_not_permitted_requests_again);
  RUN_TEST(test_control_refused_drops_everything);
  RUN_TEST(test_control_incline_rounded_and_clamped);
  RUN_TEST(test_control_stale_response_ignored);
  RUN_TEST(test_control_reset_on_link_loss);
  RUN_TEST(test_control_belt_stop_drops_targets);
  RUN_TEST(test_command_parse);
  RUN_TEST(test_command_parse_rejects);
  RUN_TEST(test_mailbox_fifo_and_full);
  RUN_TEST(test_workout_parse_ok);
  RUN_TEST(test_workout_parse_errors);
  RUN_TEST(test_session_never_starts_belt);
  RUN_TEST(test_session_belt_stop_pauses_until_explicit_resume);
  RUN_TEST(test_encode_treadmill_data_roundtrip);
  RUN_TEST(test_encode_treadmill_data_minimal);
  RUN_TEST(test_parse_control_request);
  RUN_TEST(test_workout_load_validation);
  RUN_TEST(test_workout_steps_and_finish);
  RUN_TEST(test_workout_pause_freezes_clock);
  RUN_TEST(test_workout_late_tick_skips_elapsed_steps);
  RUN_TEST(test_broadcast_incline_tenths);
  RUN_TEST(test_broadcast_adv_footpod_and_proxy_fit);
  RUN_TEST(test_broadcast_adv_too_long_is_refused);
  RUN_TEST(test_broadcast_beacon_and_random_address);
  RUN_TEST(test_ota_needs_boot_and_stopped_belt);
  RUN_TEST(test_ota_one_boot_one_upload);
  RUN_TEST(test_ota_reboot_waits_for_delay_and_stopped_belt);
  RUN_TEST(test_ota_stalled_upload_times_out);
  RUN_TEST(test_rollback_check);
  RUN_TEST(test_ha_discovery_topics_and_payload);
  RUN_TEST(test_ha_too_small_buffer_writes_nothing_usable);
  RUN_TEST(test_ha_state_payload);
  RUN_TEST(test_ha_pacer);
  return UNITY_END();
}
