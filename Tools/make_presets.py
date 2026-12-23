#!/usr/bin/env python3
"""Writes Source/Presets/FactoryBank.inc: the generated part of the factory library.

Every preset comes from a category template and a fixed seed, so the file is reproducible.
Run from the repository root:  python3 Tools/make_presets.py
"""
import random, re, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# ------------------------------------------------------------------ parameter IDs (mirror of Source/Core/Params.cpp)
ENG = "on level pan coarse fine a d s r ftype cut res drive ktrk fenv fa fd fs fr uni det spr vel out".split()
IDS = set()
for k in range(1, 5):
    IDS |= {f"e{k}_{p}" for p in ENG}
    IDS |= {f"e{k}_fx{s}_{p}" for s in (1, 2, 3) for p in "on type mix p1 p2 p3".split()}
    IDS |= {f"e{k}_sx_{p}" for p in "mode amt param mix".split()}
    IDS |= {f"send{k}{b}" for b in range(1, 5) if b != k}
for o in (1, 2):
    IDS |= {f"osc{o}_{p}" for p in "table pos coarse fine level phase".split()}
IDS |= set("""fm_mode fm_amt sync sub noise sp_count sp_tilt sp_odd sp_stretch sp_shift sp_formf sp_forma sp_morph sp_animr sp_anima
sp_dist sp_phase tx_mode tx_sample tx_pos tx_posr tx_size tx_dens tx_pitch tx_pitr tx_rev tx_pan tx_shape tx_scan tx_freeze tx_start
tx_end tx_key mu_algo mu_int mu_pd mu_warp mu_fold mu_ring mu_ratio mu_am mu_bits mu_srr mu_chaos mu_seed master width msat mlow mmid
mhigh mcomp limiter tempo vmode poly prio glide bend mpe quality midiout route gtype gcut gres sx_mode sx_amt sx_param sx_mix fx_par
route_fb ir_user morph_on morph_x morph_y morph_amt morph_smooth chaos_rate arp_on arp_mode arp_sync arp_div arp_rate arp_oct arp_gate
arp_swing arp_human arp_velvar arp_prob arp_rnd arp_dir arp_len arp_retrig arp_latch seq_on seq_mode seq_sync seq_div seq_rate seq_swing
seq_human seq_poly seq_trig seq_latch seq_len seq_dir seq_pat""".split())
for i in range(1, 5):
    IDS |= {f"lfo{i}_{p}" for p in "shape rate sync div mode phase depth".split()}
    IDS |= {f"mot{i}_{p}" for p in "div smooth phase mode".split()}
for i in (1, 2):
    IDS |= {f"rnd{i}_rate", f"rnd{i}_smooth", f"stp{i}_div", f"stp{i}_glide"}
for s in range(1, 9):
    IDS |= {f"fx{s}_{p}" for p in "on type mix p1 p2 p3".split()}
DISCRETE_SUFFIX = ("_on", "_ftype", "_uni", "_out", "_table", "_type", "_mode", "_sync", "_div", "_shape")
DISCRETE = {"fm_mode", "sync", "tx_mode", "tx_sample", "tx_freeze", "tx_key", "mu_algo", "vmode", "poly", "prio", "bend", "mpe",
            "quality", "midiout", "route", "gtype", "sx_mode", "fx_par", "route_fb", "ir_user", "limiter"}
def modulatable(i):
    return i in IDS and i not in DISCRETE and not i.endswith(DISCRETE_SUFFIX) and not i.startswith(("arp_", "seq_"))
LANES = "on vel gate prob pitch oct ratchet accent tie slide len mod".split()

# Sources (Src enum)
LFO, MOT, RND, STP, CHAOS, SEQ, ARP, VEL, AT, WHEEL, KEY, AMP, FIL = 1, 5, 9, 11, 13, 14, 15, 16, 17, 22, 23, 24, 28

class P:
    def __init__(s, rng):
        s.v, s.mods, s.lanes, s.r = {}, [], {}, rng
    def __setitem__(s, k, x):
        assert k in IDS, k
        s.v[k] = x
    def __getitem__(s, k):
        return s.v.get(k)
    def mod(s, src, dst, amt):
        assert modulatable(dst), dst
        s.mods.append((src, dst, amt))
    def lane(s, name, vals):
        assert name in LANES
        s.lanes[name] = vals
    def fx(s, slot, t, mix, a=0.5, b=0.5, c=0.5):
        s[f"fx{slot}_type"], s[f"fx{slot}_mix"], s[f"fx{slot}_p1"], s[f"fx{slot}_p2"], s[f"fx{slot}_p3"] = t, mix, a, b, c
    def body(s):
        out = []
        for k, x in s.v.items():
            out.append(f"{k}={fmt(x)}")
        out += [f"~{a}>{b}={fmt(c)}" for a, b, c in s.mods[:12]]
        out += [f"#{n}:" + ",".join(fmt(x) for x in v) for n, v in s.lanes.items()]
        return " ".join(out)
def fmt(x):
    if isinstance(x, bool):
        return "1" if x else "0"
    if isinstance(x, int):
        return str(x)
    t = f"{x:.3f}".rstrip("0").rstrip(".")
    return t if t not in ("-0", "") else "0"

U = lambda r, a, b: round(r.uniform(a, b), 3)
def env(p, k, a, d, s, r):
    p[f"e{k}_a"], p[f"e{k}_d"], p[f"e{k}_s"], p[f"e{k}_r"] = a, d, s, r
def reverb(p, slot, r, size=0.7, mix=0.35):
    t = r.choice([14, 14, 15, 19]) if size > 0.5 else r.choice([14, 19])
    if t == 15:
        p.fx(slot, 15, mix, size, 0, U(r, 0.2, 0.6))
    elif t == 19:
        p.fx(slot, 19, mix * 0.9, size, U(r, 0.3, 0.7), U(r, 0.4, 0.9))
    else:
        p.fx(slot, 14, mix, size, U(r, 0, 0.35), U(r, 0.2, 0.6))
SCALES = [[0, 3, 5, 7, 10], [0, 2, 3, 7, 8], [0, 2, 4, 7, 9], [0, 1, 5, 7, 10], [0, 3, 6, 9], [0, 2, 3, 5, 7, 8, 10]]
def notes_from(r, n, scale, spread=2):
    out = []
    for _ in range(n):
        o = r.choice(range(-1, spread)) if spread > 1 else 0
        out.append(r.choice(scale) + 12 * o)
    return out

# ------------------------------------------------------------------ category templates
def pad(p, r):
    p["osc1_table"] = r.choice([0, 3, 9, 10, 12, 4, 2]); p["osc1_pos"] = U(r, 0.1, 0.8)
    p["osc2_table"] = r.choice([0, 3, 12, 6, 9]); p["osc2_level"] = U(r, 0.25, 0.6); p["osc2_pos"] = U(r, 0, 1); p["osc2_fine"] = U(r, 4, 14)
    p["e1_uni"] = r.randint(3, 6); p["e1_det"] = U(r, 9, 24); p["e1_spr"] = U(r, 0.6, 1)
    env(p, 1, U(r, 0.5, 1.8), 1.5, 0.85, U(r, 1.6, 4)); p["e1_cut"] = U(r, 1400, 6000); p["e1_fenv"] = U(r, 0, 0.25); p["e1_fa"] = U(r, 0.5, 2)
    if r.random() < 0.6:
        p["e2_on"] = 1; p["e2_level"] = U(r, 0.25, 0.45); p["sp_count"] = r.randint(16, 40); p["sp_anima"] = U(r, 0.4, 1); p["sp_animr"] = U(r, 0.05, 0.3)
        env(p, 2, U(r, 1, 2.2), 1, 1, U(r, 2, 4))
    p["lfo1_rate"] = U(r, 0.04, 0.2); p.mod(LFO, "osc1_pos", U(r, 0.15, 0.4))
    p["lfo2_rate"] = U(r, 0.05, 0.15); p.mod(LFO + 1, "e1_cut", U(r, 0.06, 0.18))
    p.fx(1, 9, U(r, 0.25, 0.45)); reverb(p, 2, r, U(r, 0.6, 0.85), U(r, 0.3, 0.45))
def lead(p, r):
    p["osc1_table"] = r.choice([0, 1, 5, 6, 8, 4]); p["osc1_pos"] = U(r, 0.3, 0.9)
    p["osc2_table"] = r.choice([0, 1, 5]); p["osc2_level"] = U(r, 0.3, 0.7); p["osc2_pos"] = U(r, 0.3, 1); p["osc2_fine"] = U(r, 5, 12)
    if r.random() < 0.4:
        p["osc2_coarse"] = r.choice([7, 12, -12]); 
    if r.random() < 0.3:
        p["fm_amt"] = U(r, 0.05, 0.3)
    p["e1_uni"] = r.randint(1, 5); p["e1_det"] = U(r, 8, 22)
    env(p, 1, U(r, 0.002, 0.02), 0.6, U(r, 0.6, 0.9), U(r, 0.12, 0.4)); p["e1_ftype"] = r.choice([1, 5, 6]); p["e1_cut"] = U(r, 2200, 7500)
    p["e1_res"] = U(r, 0.1, 0.4); p["e1_fenv"] = U(r, 0.15, 0.45); p["e1_fd"] = U(r, 0.15, 0.5); p["e1_fs"] = U(r, 0.2, 0.5)
    p["vmode"] = r.choice([1, 2]); p["glide"] = U(r, 0.03, 0.12)
    p["lfo1_rate"] = U(r, 4.5, 6); p.mod(WHEEL, "e1_fine", 0.0); p.mods.pop(); p.mod(LFO, "e1_fine", U(r, 0.02, 0.05))
    p.mod(WHEEL, "e1_cut", U(r, 0.2, 0.4))
    p.fx(1, 13, U(r, 0.18, 0.3), U(r, 0.3, 0.6), U(r, 0.3, 0.5), U(r, 0.2, 0.5)); reverb(p, 2, r, U(r, 0.4, 0.65), 0.25)
def bass(p, r):
    p["osc1_table"] = r.choice([0, 1, 5, 10, 8]); p["osc1_pos"] = U(r, 0.3, 1); p["e1_coarse"] = -12; p["sub"] = U(r, 0.3, 0.7)
    if r.random() < 0.5:
        p["osc2_table"] = r.choice([0, 1]); p["osc2_level"] = U(r, 0.25, 0.5); p["osc2_fine"] = U(r, -10, -4)
    p["e1_ftype"] = r.choice([5, 5, 6, 8]); p["e1_cut"] = U(r, 220, 900); p["e1_res"] = U(r, 0.1, 0.5); p["e1_drive"] = U(r, 0.15, 0.6)
    p["e1_fenv"] = U(r, 0.25, 0.6); p["e1_fd"] = U(r, 0.1, 0.4); p["e1_fs"] = U(r, 0.05, 0.3)
    env(p, 1, 0.002, U(r, 0.3, 1), U(r, 0.4, 0.8), U(r, 0.08, 0.25)); p["vmode"] = r.choice([0, 1, 2]); p["glide"] = U(r, 0, 0.08)
    if r.random() < 0.4:
        p["e4_on"] = 1; p["e4_level"] = U(r, 0.25, 0.45); p["mu_algo"] = r.choice([1, 2, 8]); p["mu_int"] = U(r, 0.2, 0.6); p["e4_coarse"] = -12
        env(p, 4, 0.002, 0.5, 0.6, 0.15); p["e4_cut"] = U(r, 800, 2500)
    p["msat"] = U(r, 0.1, 0.35)
    if r.random() < 0.5:
        p["lfo1_sync"] = 1; p["lfo1_div"] = r.choice([10, 13, 7]); p.mod(LFO, "e1_cut", U(r, 0.15, 0.35))
def atmospheric(p, r):
    p["e1_on"] = 0; p["e3_on"] = 1; p["tx_sample"] = r.choice([0, 2, 3, 5]); p["tx_size"] = U(r, 0.15, 0.5); p["tx_dens"] = U(r, 10, 40)
    p["tx_posr"] = U(r, 0.2, 0.7); p["tx_scan"] = U(r, 0.02, 0.2); p["tx_pan"] = U(r, 0.6, 1); env(p, 3, U(r, 0.8, 2), 1, 1, U(r, 3, 5))
    p["e3_cut"] = U(r, 2000, 8000)
    p["e2_on"] = 1; p["e2_level"] = U(r, 0.3, 0.5); p["sp_count"] = r.randint(20, 48); p["sp_anima"] = U(r, 0.6, 1); p["sp_animr"] = U(r, 0.04, 0.15)
    p["sp_tilt"] = U(r, -5, -1); env(p, 2, U(r, 1, 2.5), 1, 1, U(r, 3, 5))
    if r.random() < 0.5:
        p["e2_coarse"] = r.choice([-12, 12, 7])
    p["lfo1_rate"] = U(r, 0.03, 0.1); p.mod(LFO, "e3_cut", U(r, 0.1, 0.25)); p.mod(MOT, "tx_pos", U(r, 0.15, 0.35)); p["mot1_div"] = r.choice([0, 1, 2])
    reverb(p, 1, r, U(r, 0.75, 0.95), U(r, 0.4, 0.55)); p.fx(2, r.choice([11, 12, 10]), U(r, 0.2, 0.35), U(r, 0.05, 0.3), U(r, 0.3, 0.6), U(r, 0.4, 0.8))
def drone(p, r):
    p["osc1_table"] = r.choice([10, 12, 7, 2, 13]); p["osc1_pos"] = U(r, 0.2, 0.7); p["e1_coarse"] = -12; p["sub"] = U(r, 0.2, 0.6)
    p["e1_uni"] = r.randint(2, 4); p["e1_det"] = U(r, 6, 14); env(p, 1, U(r, 1, 2.5), 1, 1, 4); p["e1_ftype"] = r.choice([5, 1, 8]); p["e1_cut"] = U(r, 300, 1200)
    p["e1_res"] = U(r, 0.2, 0.45)
    p["e4_on"] = 1; p["e4_level"] = U(r, 0.3, 0.5); p["mu_algo"] = r.choice([4, 8, 0, 3]); p["mu_int"] = U(r, 0.25, 0.6); p["mu_chaos"] = U(r, 0.1, 0.4)
    p["e4_coarse"] = r.choice([-12, -24, 0]); env(p, 4, U(r, 1.5, 2.5), 1, 1, 4); p["e4_cut"] = U(r, 500, 1800)
    p["chaos_rate"] = U(r, 0.05, 0.2); p.mod(CHAOS, "e1_cut", U(r, 0.12, 0.25)); p.mod(CHAOS, "mu_int", U(r, 0.15, 0.3)); p["lfo2_rate"] = U(r, 0.03, 0.08)
    p.mod(LFO + 1, "osc1_pos", U(r, 0.2, 0.4))
    p.fx(1, 16, U(r, 0.15, 0.3), U(r, 0.4, 0.8), U(r, 0.5, 0.75), U(r, 0.2, 0.5)); reverb(p, 2, r, U(r, 0.7, 0.9), 0.35)
def cinematic(p, r):
    p["e1_level"] = U(r, 0.4, 0.6); p["osc1_table"] = r.choice([12, 3, 10, 2]); p["osc1_pos"] = U(r, 0.2, 0.7); p["e1_uni"] = 3; env(p, 1, U(r, 0.8, 1.6), 1, 1, 3)
    p["e1_cut"] = U(r, 1500, 4000)
    for k in r.sample([2, 3, 4], 2):
        p[f"e{k}_on"] = 1; p[f"e{k}_level"] = U(r, 0.3, 0.5); env(p, k, U(r, 1, 2.2), 1, 1, U(r, 2.5, 4))
        if k == 2:
            p["sp_count"] = r.randint(24, 48); p["sp_anima"] = U(r, 0.5, 1); p["sp_animr"] = U(r, 0.08, 0.2); p["sp_stretch"] = U(r, -0.1, 0.25)
        if k == 3:
            p["tx_sample"] = r.choice([0, 2, 5]); p["tx_size"] = U(r, 0.2, 0.4); p["tx_dens"] = U(r, 12, 24); p["tx_posr"] = U(r, 0.1, 0.4)
        if k == 4:
            p["mu_algo"] = r.choice([0, 4, 8]); p["mu_int"] = U(r, 0.3, 0.55); p["e4_coarse"] = -12; p["e4_cut"] = U(r, 1000, 2500)
    p["lfo1_rate"] = U(r, 0.05, 0.12); p["lfo2_rate"] = U(r, 0.07, 0.15); p.mod(LFO, "osc1_pos", U(r, 0.2, 0.35)); p.mod(MOT, "e1_cut", U(r, 0.15, 0.3))
    p["mot1_div"] = r.choice([0, 1]); p["mot2_div"] = 1; p.mod(MOT + 1, "sp_morph", U(r, 0.3, 0.6))
    reverb(p, 1, r, U(r, 0.7, 0.9), 0.4); p.fx(2, r.choice([9, 11, 13]), U(r, 0.2, 0.3), U(r, 0.1, 0.4), U(r, 0.4, 0.6), U(r, 0.4, 0.7))
def experimental(p, r):
    p["e1_on"] = 0; p["e4_on"] = 1; p["mu_algo"] = r.randint(0, 9); p["mu_int"] = U(r, 0.3, 0.8); p["mu_seed"] = U(r, 0, 100)
    for k in ("mu_fold", "mu_warp", "mu_pd", "mu_ring", "mu_chaos"):
        if r.random() < 0.45:
            p[k] = U(r, 0.1, 0.6)
    p["mu_ratio"] = U(r, 0.5, 4); env(p, 4, U(r, 0.002, 0.4), U(r, 0.3, 1.5), U(r, 0.3, 0.9), U(r, 0.3, 1.5)); p["e4_ftype"] = r.choice([1, 3, 6, 7, 8])
    p["e4_cut"] = U(r, 800, 6000); p["e4_res"] = U(r, 0.2, 0.6); p["e4_uni"] = r.randint(1, 4); p["e4_det"] = U(r, 5, 30)
    if r.random() < 0.5:
        p["e2_on"] = 1; p["e2_level"] = U(r, 0.3, 0.5); p["sp_count"] = r.randint(8, 48); p["sp_stretch"] = U(r, -0.4, 0.8); p["sp_shift"] = U(r, -150, 150)
        env(p, 2, U(r, 0.002, 0.6), 1, 0.7, 1); p["route"] = 2; p["send24"] = U(r, 0.3, 0.8)
        if r.random() < 0.5:
            p["send42"] = U(r, 0.3, 0.6); p["route_fb"] = 1
    p["chaos_rate"] = U(r, 0.1, 2); p.mod(CHAOS, "mu_seed", U(r, 0.05, 0.25)); p.mod(r.choice([LFO + 2, RND, STP]), "mu_fold" if p["mu_fold"] else "mu_int", U(r, 0.2, 0.45))
    p["lfo3_rate"] = U(r, 0.08, 1.5); p["rnd1_rate"] = U(r, 0.5, 8)
    p.fx(1, r.choice([2, 5, 6, 7, 11, 12, 16]), U(r, 0.25, 0.5), U(r, 0.2, 0.8), U(r, 0.2, 0.8), U(r, 0.2, 0.8)); p.fx(2, r.choice([13, 14, 18 if r.random() < 0.5 else 12]), 0.3, U(r, 0.3, 0.7), U(r, 0.3, 0.6), U(r, 0.3, 0.7))
    if r.random() < 0.3:
        p["e4_sx_mode"] = r.choice([2, 3, 7]); p["e4_sx_amt"] = U(r, 0.3, 0.7); p["e4_sx_param"] = U(r, 0.2, 0.7)
def organic(p, r):
    p["osc1_table"] = r.choice([12, 9, 4, 3, 0, 2]); p["osc1_pos"] = U(r, 0.05, 0.6); p["osc2_table"] = r.choice([9, 4, 12]); p["osc2_level"] = U(r, 0.2, 0.45)
    p["osc2_coarse"] = r.choice([0, 12, 19, 24]); p["e1_vel"] = U(r, 0.6, 0.9)
    env(p, 1, U(r, 0.002, 0.01), U(r, 0.5, 2), U(r, 0.05, 0.45), U(r, 0.3, 1)); p["e1_cut"] = U(r, 2000, 6000); p["e1_fenv"] = U(r, 0.1, 0.3); p["e1_fd"] = U(r, 0.3, 1); p["e1_ktrk"] = U(r, 0.2, 0.6)
    if r.random() < 0.55:
        p["e3_on"] = 1; p["e3_level"] = U(r, 0.25, 0.45); p["tx_mode"] = 1; p["tx_sample"] = r.choice([4, 2, 1]); p["tx_pos"] = 0
        env(p, 3, 0.003, U(r, 0.5, 1.5), U(r, 0.1, 0.4), U(r, 0.3, 0.8))
    p.fx(1, r.choice([8, 8, 9, 3]), U(r, 0.4, 0.7), U(r, 0.15, 0.4), U(r, 0.2, 0.4), U(r, 0.3, 0.5)); reverb(p, 2, r, U(r, 0.4, 0.65), U(r, 0.15, 0.3))
def spectral(p, r):
    p["e1_on"] = 0; p["e2_on"] = 1; p["sp_count"] = r.randint(12, 64); p["sp_tilt"] = U(r, -6, 0); p["sp_odd"] = U(r, -0.6, 0.6)
    p["sp_stretch"] = U(r, -0.3, 0.5); p["sp_forma"] = U(r, 0, 0.7); p["sp_formf"] = U(r, 400, 2500); p["sp_morph"] = U(r, 0, 1)
    p["sp_anima"] = U(r, 0, 0.9); p["sp_animr"] = U(r, 0.05, 1.5); p["sp_phase"] = U(r, 0, 1); p["e2_uni"] = r.randint(1, 3); p["e2_det"] = U(r, 5, 18)
    if r.random() < 0.5:
        env(p, 2, U(r, 0.001, 0.01), U(r, 1.2, 3.5), 0, U(r, 1.2, 3))
    else:
        env(p, 2, U(r, 0.4, 1.5), 1, 1, U(r, 1.5, 3))
    p["lfo1_rate"] = U(r, 0.05, 0.3); p.mod(LFO, "sp_formf", U(r, 0.15, 0.35)); p.mod(VEL, "sp_tilt", U(r, 0.15, 0.3))
    reverb(p, 1, r, U(r, 0.55, 0.85), 0.35)
    if r.random() < 0.4:
        p.fx(2, 5, U(r, 0.15, 0.3), U(r, 0.51, 0.56), U(r, 0.1, 0.4), U(r, 0.3, 0.8))
def granular(p, r):
    p["e1_on"] = 0; p["e3_on"] = 1; p["tx_mode"] = 0; p["tx_sample"] = r.randint(0, 5); p["tx_size"] = U(r, 0.02, 0.4)
    p["tx_dens"] = U(r, 8, 120); p["tx_posr"] = U(r, 0.02, 0.9); p["tx_pitr"] = U(r, 0, 0.4) if r.random() < 0.5 else 0; p["tx_rev"] = U(r, 0, 0.6)
    p["tx_pan"] = U(r, 0.4, 1); p["tx_shape"] = U(r, 0, 0.8); p["tx_scan"] = U(r, -0.3, 0.3); p["tx_pos"] = U(r, 0, 0.8)
    env(p, 3, U(r, 0.05, 1.2), 1, 1, U(r, 0.8, 3)); p["e3_cut"] = U(r, 2500, 12000); p["e3_uni"] = r.randint(1, 2)
    p.mod(r.choice([RND, MOT, LFO]), "tx_pos", U(r, 0.1, 0.3)); p["mot1_div"] = 1; p["rnd1_rate"] = U(r, 0.2, 2)
    p.fx(1, 12, U(r, 0.2, 0.4), U(r, 0.2, 0.6), U(r, 0.3, 0.6), U(r, 0.4, 0.9)); reverb(p, 2, r, U(r, 0.6, 0.9), 0.4)
def industrial(p, r):
    p["e1_on"] = 0; p["e4_on"] = 1; p["e4_level"] = 0.9; p["mu_algo"] = r.choice([6, 5, 9, 1, 7]); p["mu_int"] = U(r, 0.2, 0.6); p["mu_bits"] = U(r, 4, 10)
    p["mu_srr"] = U(r, 0.1, 0.4); p["mu_ring"] = U(r, 0, 0.6); p["mu_ratio"] = U(r, 1.2, 3.5)
    env(p, 4, 0.001, U(r, 0.06, 0.25), U(r, 0, 0.2), U(r, 0.05, 0.15)); p["e4_cut"] = U(r, 2500, 9000); p["e4_ftype"] = r.choice([1, 3, 6])
    p["seq_on"] = 1; p["seq_mode"] = r.choice([0, 4]); p["seq_div"] = r.choice([13, 13, 10, 16]); p["seq_len"] = r.choice([16, 12, 11, 13, 7])
    n = p["seq_len"]; p.lane("on", [1 if i == 0 or r.random() < 0.6 else 0 for i in range(16)]); p.lane("ratchet", [r.choice([1, 1, 1, 1, 2, 3, 4]) for _ in range(16)])
    p.lane("vel", [round(r.uniform(0.35, 1), 2) for _ in range(16)]); p.lane("mod", [round(r.uniform(-1, 1), 2) for _ in range(16)])
    if p["seq_mode"] == 4:
        p.lane("pitch", [r.choice([0, 0, 0, 12, -12, 7, 5]) for _ in range(16)])
    p.mod(SEQ, "mu_ratio", U(r, 0.2, 0.5)); p.mod(STP, "mu_int", U(r, 0.2, 0.5)); p.msat = None; p["msat"] = U(r, 0.2, 0.5)
    p.fx(1, r.choice([2, 1, 7]), U(r, 0.4, 0.7), U(r, 0.3, 0.7), U(r, 0.3, 0.7), U(r, 0.3, 0.7)); p.fx(2, 16, U(r, 0.15, 0.25), U(r, 0.05, 0.3), U(r, 0.5, 0.8), U(r, 0.3, 0.6))
def metallic(p, r):
    p["e1_on"] = 0; p["e2_on"] = 1; p["sp_count"] = r.randint(32, 64); p["sp_stretch"] = U(r, 0.4, 1); p["sp_shift"] = U(r, -100, 150); p["sp_tilt"] = U(r, -3, 0)
    env(p, 2, 0.001, U(r, 1, 3), 0, U(r, 1, 2.5))
    if r.random() < 0.6:
        p["e3_on"] = 1; p["tx_mode"] = 1; p["tx_sample"] = 1; p["tx_pos"] = 0; env(p, 3, 0.001, 1.5, 0, 1.2); p["e3_level"] = U(r, 0.4, 0.6); p["e3_coarse"] = r.choice([-12, -5, 0, 7])
    p.mod(VEL, "sp_stretch", U(r, 0.05, 0.15)); p.mod(KEY, "sp_shift", U(r, 0.05, 0.15))
    p.fx(1, r.choice([6, 6, 5, 10]), U(r, 0.2, 0.35), U(r, 0.5, 0.8), U(r, 0.1, 0.4), U(r, 0.3, 0.6)); p.fx(2, 19, U(r, 0.3, 0.45), U(r, 0.4, 0.8), U(r, 0.4, 0.8), U(r, 0.5, 0.9))
def impact(p, r):
    p["osc1_table"] = 0; p["osc1_pos"] = U(r, 0, 0.2); p["sub"] = U(r, 0.6, 0.9); p["e1_coarse"] = r.choice([-12, -24]); env(p, 1, 0.001, U(r, 1.4, 3), 0, U(r, 1.2, 2.5))
    p["e1_drive"] = U(r, 0.3, 0.6); p["e1_cut"] = U(r, 600, 1500); p["e1_fenv"] = U(r, 0.4, 0.65); p["e1_fd"] = U(r, 0.08, 0.25); p["e1_fs"] = 0
    p.mod(FIL, "e1_coarse", U(r, 0.15, 0.35)); p["noise"] = U(r, 0.1, 0.35)
    p["e3_on"] = 1; p["tx_mode"] = 1; p["tx_sample"] = r.choice([1, 5, 1]); p["tx_pos"] = 0; p["e3_coarse"] = r.choice([-24, -19, -12]); env(p, 3, 0.001, U(r, 1, 2.5), 0, 1.5); p["e3_level"] = U(r, 0.5, 0.7)
    if r.random() < 0.5:
        p["e2_on"] = 1; p["e2_level"] = U(r, 0.3, 0.5); p["sp_count"] = 56; p["sp_stretch"] = U(r, 0.6, 1); env(p, 2, 0.001, U(r, 1, 2), 0, 1.5)
    p.fx(1, 1, U(r, 0.25, 0.4), U(r, 0.25, 0.45), 0.4, 0.5); p.fx(2, 19, U(r, 0.35, 0.5), U(r, 0.65, 0.9), U(r, 0.2, 0.4), U(r, 0.6, 0.9)); p["msat"] = U(r, 0.3, 0.5)
def riser(p, r):
    p["e4_on"] = 1; p["mu_algo"] = r.choice([3, 0, 4, 2]); p["mu_int"] = U(r, 0.1, 0.3); p["e4_uni"] = r.randint(5, 8); p["e4_det"] = U(r, 25, 45)
    env(p, 4, U(r, 0.4, 1.2), 1, 1, 0.5); p["e4_ftype"] = r.choice([6, 3]); p["e4_cut"] = U(r, 300, 600); p["e4_res"] = U(r, 0.2, 0.45)
    p["osc1_table"] = r.choice([5, 1, 6]); p["osc1_level"] = U(r, 0.3, 0.5); p["noise"] = U(r, 0.3, 0.6); p["e1_uni"] = 5; p["e1_det"] = 30; env(p, 1, U(r, 0.5, 1.5), 1, 1, 0.5)
    p["e1_ftype"] = 3; p["e1_cut"] = U(r, 400, 700); p["e1_res"] = U(r, 0.2, 0.4)
    p["mot1_mode"] = 1; p["mot1_div"] = r.choice([1, 2]); p["mot1_smooth"] = 1
    p.mod(MOT, "e4_cut", U(r, 0.4, 0.6)); p.mod(MOT, "e1_cut", U(r, 0.45, 0.6)); p.mod(MOT, "e4_coarse", U(r, 0.08, 0.2)); p.mod(MOT, "mu_int", U(r, 0.3, 0.5)); p.mod(MOT, "osc1_pos", 0.5)
    p.fx(1, 10, U(r, 0.25, 0.4), U(r, 0.2, 0.5), 0.5, U(r, 0.6, 0.8)); reverb(p, 2, r, U(r, 0.6, 0.85), 0.35)
def texture(p, r):
    p["e1_on"] = 0; p["e3_on"] = 1; p["tx_sample"] = r.choice([3, 0, 4, 2]); p["tx_size"] = U(r, 0.01, 0.08); p["tx_dens"] = U(r, 15, 100); p["tx_posr"] = U(r, 0.4, 1)
    p["tx_pitr"] = U(r, 0.1, 0.7); p["tx_pan"] = 1; p["tx_rev"] = U(r, 0.1, 0.5); p["tx_shape"] = U(r, 0.2, 0.9); env(p, 3, U(r, 0.2, 1), 1, 1, U(r, 1.5, 3))
    p["e3_ftype"] = r.choice([0, 3, 7, 2]); p["e3_cut"] = U(r, 600, 4500); p["e3_res"] = U(r, 0.2, 0.6)
    if r.random() < 0.5:
        p["sx_mode"] = r.choice([1, 2, 3, 6, 8]); p["sx_amt"] = U(r, 0.4, 0.9); p["sx_param"] = U(r, 0.1, 0.6); p["sx_mix"] = U(r, 0.4, 0.8)
    else:
        p["e3_sx_mode"] = r.choice([2, 3, 7]); p["e3_sx_amt"] = U(r, 0.3, 0.8); p["e3_sx_param"] = U(r, 0.1, 0.6)
    p.mod(RND, "e3_cut", U(r, 0.1, 0.3)); p["rnd1_rate"] = U(r, 0.3, 4); p.mod(LFO, "tx_dens", U(r, 0.1, 0.3)); p["lfo1_rate"] = U(r, 0.05, 0.4)
    p.fx(1, r.choice([12, 15, 11]), U(r, 0.3, 0.45), U(r, 0.3, 0.7), U(r, 0, 0.4) if True else 0, U(r, 0.5, 1)); reverb(p, 2, r, U(r, 0.7, 0.95), 0.4)
def sequence(p, r):
    scale = r.choice(SCALES)
    p["osc1_table"] = r.choice([0, 1, 5, 8, 9, 6]); p["osc1_pos"] = U(r, 0.2, 0.8); p["osc2_table"] = r.choice([0, 9, 1]); p["osc2_level"] = U(r, 0.2, 0.5); p["osc2_coarse"] = r.choice([0, 12, 7])
    env(p, 1, 0.002, U(r, 0.15, 0.5), U(r, 0, 0.35), U(r, 0.12, 0.35)); p["e1_ftype"] = r.choice([1, 5, 6, 8]); p["e1_cut"] = U(r, 700, 2500); p["e1_res"] = U(r, 0.2, 0.5)
    p["e1_fenv"] = U(r, 0.25, 0.5); p["e1_fd"] = U(r, 0.08, 0.3); p["e1_fs"] = 0.05
    if r.random() < 0.5:
        p["arp_on"] = 1; p["arp_mode"] = r.choice([0, 2, 4, 5, 8, 9]); p["arp_div"] = r.choice([10, 13, 12, 15]); p["arp_oct"] = r.randint(1, 3); p["arp_gate"] = U(r, 0.35, 0.8)
        p["arp_swing"] = U(r, 0, 0.25); p["arp_len"] = r.choice([16, 12, 8, 7, 5])
    else:
        p["seq_on"] = 1; p["seq_mode"] = r.choice([0, 4, 4, 1]); p["seq_div"] = r.choice([13, 13, 10, 12, 16]); p["seq_len"] = r.choice([16, 16, 12, 11, 7, 5, 13])
        p["seq_swing"] = U(r, 0, 0.3); p["seq_poly"] = r.choice([1, 0, 2])
        p.lane("pitch", notes_from(r, 16, scale)); p.lane("on", [1 if i == 0 or r.random() < 0.75 else 0 for i in range(16)])
        p.lane("vel", [round(r.uniform(0.4, 1), 2) for _ in range(16)]); p.lane("gate", [round(r.uniform(0.3, 1), 2) for _ in range(16)])
        p.lane("ratchet", [r.choice([1] * 8 + [2, 3]) for _ in range(16)]); p.lane("mod", [round(r.uniform(-1, 1), 2) for _ in range(16)])
        if r.random() < 0.4:
            p.lane("slide", [1 if r.random() < 0.2 else 0 for _ in range(16)])
        p.mod(SEQ, "e1_cut", U(r, 0.2, 0.45))
    p["lfo2_rate"] = U(r, 0.05, 0.2); p.mod(LFO + 1, "osc1_pos", U(r, 0.15, 0.35))
    p.fx(1, 13, U(r, 0.2, 0.35), U(r, 0.25, 0.55), U(r, 0.3, 0.55), U(r, 0.3, 0.7)); reverb(p, 2, r, U(r, 0.5, 0.75), 0.25)

TEMPLATES = {"Pads": pad, "Leads": lead, "Bass": bass, "Atmospheric": atmospheric, "Drones": drone, "Cinematic": cinematic,
             "Experimental": experimental, "Organic": organic, "Spectral": spectral, "Granular": granular, "Industrial": industrial,
             "Metallic": metallic, "Impacts": impact, "Risers": riser, "Textures": texture, "Sequences": sequence}
WORDS = {
    "Pads": (["Velvet", "Moss", "Linen", "Glacier", "Slow", "Amber", "Soft", "Hollow", "Wide", "Pale", "Drifting", "Warm", "Faded"],
             ["Canopy", "Horizon", "Choir", "Field", "Veil", "Harbour", "Window", "Weather", "Cloud", "Lantern", "Room", "Shore"]),
    "Leads": (["Neon", "Copper", "Sharp", "Bright", "Wired", "Red", "Signal", "Silver", "Hot", "Lucid"],
              ["Line", "Whistle", "Wire", "Voice", "Beam", "Saw", "Call", "Thread", "Edge", "Ribbon"]),
    "Bass": (["Low", "Heavy", "Tar", "Ember", "Rubber", "Dark", "Street", "Iron", "Deep", "Thick"],
             ["Engine", "Floor", "Pulse", "Weight", "Root", "Ground", "Motor", "Current", "Grit", "Foundation"]),
    "Atmospheric": (["Night", "Mist", "Distant", "Cold", "Blue", "Hidden", "Northern", "Quiet", "Grey", "Still"],
                    ["Station", "Tide", "Fog", "Valley", "Air", "Coast", "Signal", "Dawn", "Lake", "Platform"]),
    "Drones": (["Black", "Endless", "Under", "Old", "Slow", "Heavy", "Low", "Burnt", "Iron", "Vast"],
               ["Ocean", "Hum", "Engine", "Cathedral", "Plain", "Tunnel", "Reactor", "Cavern", "Monolith", "Horizon"]),
    "Cinematic": (["Last", "Rising", "Broken", "Golden", "Final", "Silent", "Burning", "Lost", "Northern", "Open"],
                  ["Empire", "Frontier", "Signal", "Passage", "Kingdom", "Orbit", "Witness", "Archive", "Exodus", "Light"]),
    "Experimental": (["Folded", "Chaotic", "Recursive", "Strange", "Glitched", "Inverted", "Fractal", "Unstable", "Feral", "Mutant"],
                     ["Machine", "Garden", "Lattice", "Organism", "Code", "Circuit", "Swarm", "Theory", "Process", "Logic"]),
    "Organic": (["Wooden", "Felt", "Cashmere", "Hand", "Old", "Linen", "Soft", "Walnut", "Paper", "Clay"],
                ["Keys", "Harp", "Kalimba", "Piano", "Pluck", "Marimba", "Box", "Strings", "Bells", "Lyre"]),
    "Spectral": (["Prism", "Glass", "Partial", "Stretched", "Clear", "Shifted", "Formant", "Ghost", "Crystal", "Ultra"],
                 ["Bell", "Organ", "Spectrum", "Vowel", "Bloom", "Halo", "Series", "Choir", "Mirror", "Aura"]),
    "Granular": (["Scattered", "Grain", "Dust", "Frozen", "Granite", "Pollen", "Sand", "Shattered", "Fine", "Tiny"],
                 ["Cloud", "Memory", "Storm", "Breath", "Archive", "Rain", "Field", "Haze", "Swarm", "Tape"]),
    "Industrial": (["Broken", "Steel", "Rust", "Factory", "Diesel", "Pneumatic", "Grinding", "Hydraulic", "Welded", "Sheet"],
                   ["Relay", "Press", "Conveyor", "Valve", "Piston", "Line", "Gear", "Hammer", "Turbine", "Drill"]),
    "Metallic": (["Struck", "Bronze", "Tin", "Steel", "Copper", "Hanging", "Bent", "Brass", "Chrome", "Cast"],
                 ["Plate", "Gong", "Girder", "Bowl", "Chime", "Rail", "Spring", "Sheet", "Bell", "Pipe"]),
    "Impacts": (["Black", "Heavy", "Thunder", "Granite", "Dead", "Titan", "Hollow", "Concrete", "Distant", "Iron"],
                ["Door", "Hit", "Drop", "Slam", "Boom", "Strike", "Fall", "Gate", "Blow", "Quake"]),
    "Risers": (["Arc", "Rising", "Climbing", "Tension", "Ascending", "Pressure", "Charge", "Lift", "Vortex", "Surge"],
               ["Weld", "Tide", "Storm", "Alarm", "Engine", "Wave", "Sweep", "Wind", "Spiral", "Beam"]),
    "Textures": (["Rain", "Static", "Crackle", "Glass", "Ice", "Paper", "Fizz", "Ash", "Ember", "Frost"],
                 ["Copper", "Cloth", "Field", "Shards", "Drops", "Rustle", "Sparks", "Dust", "Bubbles", "Insects"]),
    "Sequences": (["Morse", "Lantern", "Pulse", "Circuit", "Clockwork", "Night", "Neon", "Prime", "Signal", "Orbit"],
                  ["Garden", "Steps", "Runner", "Pattern", "Code", "Spiral", "Ladder", "City", "Machine", "Loop"]),
}
TAGS = {"Pads": "pad warm evolving", "Leads": "lead mono expressive", "Bass": "bass low", "Atmospheric": "ambient space", "Drones": "drone dark",
        "Cinematic": "cinematic layered", "Experimental": "experimental chaos", "Organic": "keys pluck acoustic", "Spectral": "additive spectral",
        "Granular": "granular cloud", "Industrial": "industrial rhythm", "Metallic": "metal bell", "Impacts": "hit boom", "Risers": "riser tension",
        "Textures": "texture noise", "Sequences": "sequence arp rhythm"}

def existing_names():
    s = open(os.path.join(ROOT, "Source/Presets/PresetManager.cpp")).read()
    return set(re.findall(r'\{ "([^"]+)", "[A-Z][a-z]+", "', s))

def demo_layers():
    """Layers of the demo pieces in Tests/Demos.cpp, so the demos can be played from the library."""
    s = open(os.path.join(ROOT, "Tests/Demos.cpp")).read()
    hall = re.search(r'const juce::String hall = "([^"]*)"', s).group(1)
    out = []
    for name, rest in re.findall(r'\{ "([a-z][a-z ,()]+)", -\d+, ((?:"[^"]*"(?: \+ hall)?(?: \+ )?)+)', s):
        body = "".join(re.findall(r'"([^"]*)"', rest)) + (hall.replace("fx1_", "fx4_") if "+ hall" in rest else "")
        if "osc1_" not in body and "e2_" not in body and "e3_" not in body and "e4_" not in body:
            continue  # the scene-morph layer carries its sounds in scenes
        out.append((name, body))
    scenes = re.search(r'\{ "morph of four scenes".*?\{ \{ "morph_x".*?\} \} \} \},\s*\{ (".*?) \} \},', s, re.S)
    if scenes:
        for i, sc in enumerate(re.split(r'\+ hall,', scenes.group(1))):
            body = "".join(re.findall(r'"([^"]*)"', sc))
            if body:
                out.append((["morph forest", "morph ice", "morph cloud", "morph ember"][i], body + hall.replace("fx1_", "fx4_")))
    # Slow attacks in the demos are timed to the piece; as presets they should speak within two seconds.
    out = [(n, re.sub(r"\b(e[1-4]_a)=([0-9.]+)", lambda m: f"{m.group(1)}={min(float(m.group(2)), 1.5):g}", b)) for n, b in out if n != "rise"]
    return out

def main():
    taken = existing_names()
    rows = []
    demo_cat = {"ice drops": "Spectral", "sub": "Bass", "reversed piano": "Organic", "pulse": "Bass", "relay": "Industrial", "growl, seven steps": "Bass",
                "steam": "Industrial", "girder": "Metallic", "gated choir": "Sequences", "black water": "Drones", "distant bodies": "Metallic",
                "rise": "Risers", "impact": "Impacts", "frozen choir": "Atmospheric", "bending voices (MPE)": "Pads", "swarm": "Granular",
                "five against seven": "Sequences", "seven": "Sequences", "floor": "Bass", "morph forest": "Pads", "morph ice": "Spectral",
                "morph cloud": "Granular", "morph ember": "Drones"}
    for name, body in demo_layers():
        title = "Demo " + name.replace("(MPE)", "MPE").replace(",", "").title()
        rows.append((title, demo_cat.get(name, "Experimental"), "demo layer", body))
        taken.add(title)
    for ci, (cat, fn) in enumerate(TEMPLATES.items()):
        r = random.Random(1000 + ci)
        adj, noun = WORDS[cat]
        made = 0
        while made < 12:
            n = f"{r.choice(adj)} {r.choice(noun)}"
            if n in taken:
                continue
            taken.add(n)
            p = P(random.Random(hash((cat, made)) & 0xffffffff if False else (ci * 977 + made * 31 + 7)))
            fn(p, p.r)
            rows.append((n, cat, TAGS[cat], p.body()))
            made += 1
    # validation: every token must be known
    for n, c, t, b in rows:
        for tok in b.split():
            if tok.startswith("~"):
                d = tok[tok.index(">") + 1 : tok.index("=")]
                assert modulatable(d), (n, tok)
            elif tok.startswith("#"):
                assert tok[1 : tok.index(":")] in LANES, (n, tok)
            else:
                assert tok.split("=")[0] in IDS, (n, tok)
    with open(os.path.join(ROOT, "Source/Presets/FactoryBank.inc"), "w") as f:
        f.write("// Generated by Tools/make_presets.py. Edit the templates there, not this file.\n")
        for n, c, t, b in rows:
            f.write("{ " + ", ".join('"' + x.replace('"', "") + '"' for x in (n, c, t, b)) + " },\n")
    print(len(rows), "generated presets")

if __name__ == "__main__":
    main()
