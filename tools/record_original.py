#!/usr/bin/env python3
"""Record scenes from the original game, which runs in Dolphin, as traces that tools/compare_traces.py understands.

    python3 tools/record_original.py orig/rom.rvz scenes/jump scenes/swim

It starts Dolphin with the full release disc of the GameCube (GJXP51), hidden, without picture and sound, and connects to it as a
debugger. For each scene it lets the game load the level, puts Vexx at the start of the scene, gives the game the buttons of the
input script, and writes what Vexx does in each frame to original.tsv in the folder of the scene. See docs/notes/compare.md.

The addresses are those of GJXP51, from config/GJXP51/symbols.txt and src/game/player.hpp of Vexx Decompiled.
"""
import argparse
import math
import pathlib
import signal
import socket
import struct
import subprocess
import sys
import time

# ----- The game (GJXP51) -----

UPDATE_PLAYER = 0x801690A8  # Update__13CPlayerObjectFf; r3 is the player
PAD_READ = 0x80036514       # PADRead; r3 is where it writes four PADStatus of 12 bytes. Its code is replaced, see Game.
RESTART_LEVEL = 0x80154A58  # RestartLevel__11CJinxedGameFPCcPCc (game, file, start): drops all levels, then loads one
GET_CAMERA = 0x80197AB0     # GetJinxedCamera__13CPlayerObjectFv
STICK_ANGLE = 0x80119EA8    # InputRotationAdjust__18CThirdPersonCameraCFv: where the camera looks, for the stick
FIRST_ACTOR_BY_NAME = 0x8012709C  # FirstActorByName__10CActorTreeCFPCc; the tree is at +172 of the level, the level at +88 of an actor
LEVEL_OF_ACTOR, ACTORS_OF_LEVEL, IS_ACTIVE = 88, 172, 46
SET_POSITION = 0x800D2BA0   # SetPosition__6CActorFRC7vector3
PUSH_LEVEL = 0x80042EFC     # PushLevelSoon__5CGameFRCQ25CGame18CLevelCreationInfo; the file name is the first word that r4 points to
GAME_VTABLE = 0x802B1EF0    # __vt__11CJinxedGame; its entry 38 decides the time of a frame (DoUpdate__5CGameFv)
GAME = 0x802A78DC           # _g_JinxedGame; its levels are a vector at +8, the file name of a level is at +44
PLAYER_VTABLE = 0x802B4220  # __vt__13CPlayerObject; the player points to it at +608

# Where the values are, from the player (player.hpp, actor.hpp and actor_components.hpp of Vexx Decompiled). Some are in parts of
# their own, which the player points to.
PLACE = 72           # m_position, three floats; it is SOLE above his feet
ROTATION = 244       # CSchizoRotation: is it a quaternion (int), the quaternion x y z w, then the angles pitch, yaw, roll in radians
PHYSICS = 276        # CBasicPhysics*; its m_velocity is at +28
MODE = 324           # CActorMode*; m_current is at +0
HEALTH = 512         # CActorHealth*; m_health is at +4
ON_GROUND = 2124     # int, the result of the frame before
VTABLE = 608
SOLE = 0.62          # as Vexx::kSole of the port

# The number of each mode and its name, from m_ModeTable of CPlayerObject (PlayerObject.cpp)
MODES = {
    1: "idle", 2: "sneak", 3: "walk", 4: "jog", 5: "run", 6: "push", 7: "lift_object", 8: "idle_carrying_object", 9: "walk_carrying_object",
    10: "jump_carrying_object", 11: "fall_carrying_object", 12: "throw_object", 13: "throw_object_air", 24: "crouch", 25: "crouched_skid",
    26: "first_person", 27: "fly", 28: "jump", 29: "double_jump", 30: "fall", 31: "jump_from_slide", 32: "fall_from_slide", 33: "glide",
    34: "glide_dive", 35: "glide_brake", 36: "stone_run", 37: "long_jump", 38: "ledge_hang", 39: "ledge_shimmy_left",
    40: "ledge_shimmy_right", 41: "ledge_pullup", 42: "climb", 43: "climb_down", 44: "climb_left", 45: "climb_right", 46: "climb_idle",
    47: "climb_leap_anticipate", 48: "climb_leap_fall", 49: "climb_leap_catch", 50: "catch_to_shimmy", 51: "monkeybar_forward",
    52: "monkeybar_idle_left", 53: "monkeybar_idle_right", 54: "dangle_idle", 55: "dangle_break", 56: "ground_blast", 57: "punch1",
    58: "punch2", 59: "punch3", 60: "punch3_alt", 61: "uppercut", 62: "uppercut_alt", 63: "surface_idle", 64: "surface_swim",
    65: "underwater_idle", 66: "underwater_swim", 67: "dummy_swim_down", 68: "dummy_swim_up", 70: "water_burst_leap",
    71: "water_normal_leap", 72: "leap_from_water_to_shore", 73: "pole_climb", 74: "pole_climb_down_left", 75: "pole_climb_down_right",
    76: "pole_climb_onto", 77: "pole_idle_left", 78: "pole_idle_right", 79: "pole_climb_leap", 80: "pole_sit", 81: "pole_sit_leap",
    82: "wall_grab", 83: "wall_jump", 84: "wall_jump_fall", 85: "pulse_jump", 86: "slope_slide", 87: "slope_slide_uncontrolled",
    88: "slope_slide_belly_splat", 89: "skid_left_facing", 90: "skid_right_facing", 91: "flare_kick", 92: "swan_dive", 96: "wall_knockback",
    98: "cancel_jump", 99: "activate_shaman", 100: "nudged_intentional", 101: "nudged_unintentional", 102: "knocked_back",
    103: "knocked_back_land", 104: "knocked_back_getup", 105: "flinch", 106: "flinch_backwards", 107: "nudged_water", 108: "death",
    109: "land_light", 110: "fall_panicked", 111: "on_fire", 112: "land_hard", 113: "land_hard_idle", 114: "land_splat", 115: "land_dive",
    117: "put_heart_in_gate", 118: "exit_gate", 119: "death_underwater_drowning", 120: "death_underwater_frozen",
    121: "death_squashed_or_crushed", 122: "death_quicksand", 123: "death_lava", 124: "death_fall", 125: "death_fall_region",
    126: "get_glide_powerup", 127: "get_stone_powerup", 128: "get_swim_powerup", 129: "lose_powerup", 130: "shocked", 131: "mount_ride",
    132: "dragonfly_brake", 133: "dragonfly_fall", 134: "dragonfly_fly", 135: "dragonfly_get_off", 136: "dragonfly_get_on",
    137: "dragonfly_idle", 138: "dragonfly_jump", 139: "dragonfly_lean_left", 140: "dragonfly_lean_right", 141: "beast_brake",
    142: "beast_bumpback", 143: "beast_fall", 144: "beast_get_off", 145: "beast_get_on", 146: "beast_idle", 147: "beast_idle_antsy",
    148: "beast_idle_shake", 149: "beast_jump", 150: "beast_run", 151: "sundial_idle", 152: "sundial_turn_right", 153: "sundial_turn_left",
    154: "sumo_picked_up", 155: "sumo_punched", 156: "warpgate_start", 157: "warpgate_idle", 158: "warpgate_turn_left",
    159: "warpgate_turn_right", 160: "warpgate_activate", 161: "inhibitor_shake", 162: "inhibitor_break",
    163: "dummy_climb_leap_up_anticipation", 164: "dummy_climb_leap_up_fall", 165: "dummy_climb_leap_up_catch",
    166: "dummy_climb_leap_left_anticipation", 167: "dummy_climb_leap_left_fall", 168: "dummy_climb_leap_left_catch",
    169: "dummy_climb_leap_right_anticipation", 170: "dummy_climb_leap_right_fall", 171: "dummy_climb_leap_right_catch",
    172: "dummy_jump_slowing", 174: "pole_land_on_top", 175: "fp_turn_left", 176: "fp_turn_right", 177: "idle_twitch",
    178: "idle_twitch_world1", 179: "idle_twitch_world2", 180: "idle_twitch_world3", 181: "idle_twitch_world4", 182: "idle_twitch_world5",
    183: "idle_twitch_world6", 184: "dummy_water_leap_slowing", 185: "dummy_slope_lean_left", 186: "dummy_slope_lean_right",
    187: "fake_run", 188: "fake_alarm_behind", 189: "falling_dead", 190: "landed_dead", 191: "dash_uppercut", 192: "breakout_lean_left",
    193: "breakout_lean_right", 194: "raft_idle", 195: "raft_forward", 196: "raft_brake", 197: "raft_turn_right", 198: "raft_turn_left",
    199: "got_heart", 200: "gate_blast_start", 201: "gate_blast_buildup", 202: "gate_blast_fire", 203: "gate_blast_finish",
    204: "powerup_finale", 205: "cinema_crouch", 206: "lose_glide_powerup", 207: "lose_swim_powerup", 208: "lose_stone_powerup",
    209: "falling_dead", 210: "fireball_ground", 211: "fireball_air", 212: "punch3_alt_charge", 213: "punch3_alt_full_charge",
    214: "punch3_alt_charge_hold", 215: "first_person_water", 216: "underwater_swim_level_powerup", 217: "underwater_swim_up_powerup",
    218: "underwater_swim_down_powerup", 219: "underwater_idle_powerup", 220: "fury_stab_left", 221: "fury_stab_left",
    222: "fury_stab_right", 223: "fury_end", 224: "skid_to_stop", 225: "turn_knee_up", 226: "turn_lower_knee", 227: "turn_to_run_right",
    228: "turn_to_run_left", 229: "open_doors", 230: "wall_sneak_idle", 231: "wall_sneak_move_left", 232: "wall_sneak_move_right",
    233: "wall_sneak_peek_left", 234: "wall_sneak_peek_right", 240: "ignite_gauntlets", 241: "celebration", 242: "smart_bomb",
}

# PADStatus: buttons (2 bytes), stick x and y, C stick x and y, L, R, analog A and B, error
BUTTONS = {"jump": 0x0100, "attack": 0x0200, "crouch": 0x0040, "swim": 0x0020, "behind": 0x0400, "look": 0x0800, "start": 0x1000}
STICK, DEAD_ZONE, FULL = 85, 0.2, 0.9  # GC_Input.cpp: the game makes 0 to 1 of what lies between the dead zone and the full stick


# ----- Dolphin's debugger (the remote protocol of GDB) -----

class Debugger:
    def __init__(self, host, port):
        try:
            self.socket = socket.create_connection((host, port), timeout=30)
        except OSError as error:
            sys.exit("ERROR: Dolphin does not answer at {}:{} ({}). Is it started as docs/notes/compare.md says?".format(host, port, error))
        self.socket.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)  # the packets are small and each waits for an answer
        self.rest = b""

    def send(self, text):
        data = text.encode()
        self.socket.sendall(b"$" + data + b"#" + "{:02x}".format(sum(data) % 256).encode())

    def receive(self):
        while True:
            start = self.rest.find(b"$")
            end = self.rest.find(b"#", start)
            if start >= 0 and end >= 0 and len(self.rest) >= end + 3:
                packet, self.rest = self.rest[start + 1:end], self.rest[end + 3:]
                self.socket.sendall(b"+")
                return packet.decode()
            try:
                data = self.socket.recv(65536)
            except TimeoutError:
                raise TimeoutError("the game does not stop any more") from None
            if not data:
                sys.exit("ERROR: Dolphin closed the connection")
            self.rest += data

    def ask(self, text):
        self.send(text)
        return self.receive()

    def read(self, address, size):
        answer = self.ask("m{:x},{:x}".format(address, size))
        if answer.startswith("E") or len(answer) != size * 2:
            sys.exit("ERROR: the memory at 0x{:08X} cannot be read ({})".format(address, answer))
        return bytes.fromhex(answer)

    def write(self, address, data):
        if self.ask("M{:x},{:x}:{}".format(address, len(data), data.hex())) != "OK":
            sys.exit("ERROR: the memory at 0x{:08X} cannot be written".format(address))

    def register(self, number):
        """A general register is 0 to 31; 64 is the program counter, 67 the link register."""
        return int(self.ask("p{:x}".format(number))[:8], 16)

    def stop_at(self, address, on=True):
        if self.ask("{}0,{:x},4".format("Z" if on else "z", address)) != "OK":
            sys.exit("ERROR: Dolphin takes no stop at 0x{:08X}".format(address))

    def go(self):
        """Runs until the next stop. Returns where that is."""
        return int(self.ask("c").split("40:")[1][:8], 16)  # "T0540:80007eb4;01:…;", where 40 is the program counter


# ----- The input script -----

def read_script(path):
    """Lines of "from to name [value]", as in src/input/input_script.hpp. Only what the game's controller has."""
    lines = []
    if not path:
        return lines
    known = set(BUTTONS) | {"forward", "right"}
    with open(path, encoding="utf-8") as file:
        for number, line in enumerate(file, 1):
            parts = line.split("#")[0].split()
            if not parts:
                continue
            if len(parts) not in (3, 4) or parts[2] not in known:
                sys.exit("ERROR: {}:{}: the original can only get {}".format(path, number, ", ".join(sorted(known))))
            lines.append((float(parts[0]), float(parts[1]), parts[2], float(parts[3]) if len(parts) == 4 else 1.0))
    return lines


def pad_status(script, now):
    buttons, x, y = 0, 0.0, 0.0
    for start, end, name, value in script:
        if not start <= now + 1e-4 < end:  # 1.05 seconds are the 63rd step, whatever the rounding says
            continue
        if name in BUTTONS:
            buttons |= BUTTONS[name]
        elif name == "forward":
            y += value
        else:
            x += value
    clamp = lambda value: int(round(math.copysign(DEAD_ZONE + min(abs(value), 1.0) * (FULL - DEAD_ZONE), value) * STICK)) if value else 0
    left = 255 if buttons & BUTTONS["crouch"] else 0
    right = 255 if buttons & BUTTONS["swim"] else 0
    return struct.pack(">HbbbbBBBBbx", buttons, clamp(x), clamp(y), 0, 0, left, right, 0, 0, 0)


# ----- The scenes -----

ROOT = pathlib.Path(__file__).resolve().parent.parent
DOLPHIN = "/Applications/Dolphin.app"
STEP = 1 / 60    # the time of a frame that the game gets, that of the port's traces
AFTER = 1.0      # seconds that are recorded after the last line of the input script


def start_dolphin(disc, port):
    """Dolphin hidden and in the background, with a folder of its own. Returns its process id."""
    folder = ROOT / "build/dolphin-{}".format(port)  # one for each port, so that several can run
    folder.mkdir(parents=True, exist_ok=True)
    settings = {
        "General.GDBPort": port, "Core.CPUThread": False, "Core.FastDiscSpeed": True, "Core.EmulationSpeed": 0,
        "Interface.DebugModeEnabled": True, "Interface.ConfirmStop": False, "Interface.UsePanicHandlers": False,
        "DSP.Backend": "No Audio Output", "Analytics.Enabled": False, "Analytics.PermissionAsked": True, "AutoUpdate.UpdateTrack": "",
    }
    command = ["open", "-n", "-g", "-j", "-a", DOLPHIN, "--args", "-b", "-u", str(folder), "-v", "Null", "-e", str(disc.resolve())]
    for name, value in settings.items():
        command += ["-C", "Dolphin.{}={}".format(name, value)]
    subprocess.run(command, check=True)
    for _ in range(100):
        time.sleep(0.2)
        found = subprocess.run(["lsof", "-nP", "-t", "-iTCP:{}".format(port), "-sTCP:LISTEN"], capture_output=True, text=True).stdout.split()
        if found:
            return int(found[0])
    sys.exit("ERROR: Dolphin does not listen at port {}".format(port))


class Game(Debugger):
    """The original game: runs it frame by frame."""

    def __init__(self, host, port):
        super().__init__(host, port)
        # To the main menu, as a player gets there: the archive with Vexx's own files is open then, and the movie of the intro no longer
        # holds the memory that the larger levels need. The first screens (there is no memory card) wait for a button.
        self.stop_at(PUSH_LEVEL)
        self.go()
        # A write to the memory costs Dolphin 50 ms, because it drops the code that it has compiled. A write to a register costs nothing.
        # So PADRead becomes "store r4, r5 and r6 as the first controller, and no controller in the other ports".
        self.write(PAD_READ, struct.pack(">10I", 0x90830000, 0x90A30004, 0x90C30008,  # stw r4, 0(r3); stw r5, 4(r3); stw r6, 8(r3)
                                         0x3800FFFF, 0x98030016, 0x98030022, 0x9803002E,  # li r0, -1; stb r0, 22, 34 and 46(r3)
                                         0x38600000, 0x4E800020, 0))  # li r3, 0; blr
        self.stop_at(PAD_READ)
        frame = 0
        while True:
            if self.go() == PAD_READ:
                self.press(pad_status([(0, 0.25, "jump", 1), (0.5, 0.75, "start", 1)], frame / 60 % 1))
                frame += 1
            elif "menuscreenone" in self.text(self.word(self.register(4))):
                break
        self.stop_at(PUSH_LEVEL, False)
        for _ in range(60):
            self.until(PAD_READ, pad_status([], 0))
        self.stop_at(UPDATE_PLAYER)
        # Every frame takes STEP: the function that decides it becomes "return STEP", with the number behind the code.
        function = self.word(GAME_VTABLE + 38 * 8 + 4)
        high, low = (function + 12 + 0x8000) >> 16, (function + 12) & 0xFFFF
        self.write(function, struct.pack(">IIIf", 0x3C600000 | high, 0xC0230000 | low, 0x4E800020, STEP))  # lis r3; lfs f1; blr

    def text(self, address):
        return self.read(address, 96).split(b"\0")[0].decode("latin-1").lower()

    def word(self, address):
        return struct.unpack(">I", self.read(address, 4))[0]

    def levels(self):
        game = self.word(GAME)
        if not game:
            return []
        first, last = struct.unpack(">II", self.read(game + 12, 8))
        return [self.text(self.word(self.word(level) + 44)) for level in range(first, last, 4)]

    def set_register(self, number, value):
        if self.ask("P{:x}={:08x}".format(number, value)) != "OK":
            sys.exit("ERROR: register {} cannot be written".format(number))

    def call(self, function, *arguments):
        """Returns r3 and f1. Calls a function of the game from the start of the function where it stands, and comes back to the same place."""
        here = self.register(64)
        kept = {number: self.register(number) for number in [*range(13), 65, 66, 67]}
        first = self.ask("p21")  # f1
        for index, value in enumerate(arguments):
            self.set_register(3 + index, value)
        self.set_register(67, here)
        self.set_register(64, function)
        if self.go() != here:
            sys.exit("ERROR: the game did not come back from 0x{:08X}".format(function))
        result = self.register(3), struct.unpack(">d", bytes.fromhex(self.ask("p21")[:16]))[0]
        for number, value in kept.items():
            self.set_register(number, value)
        self.ask("P21=" + first)
        return result

    def spare(self, data):
        """Puts data below the stack, where nothing is, and returns where."""
        address = (self.register(1) - 0x1000) & ~7
        self.write(address, data)
        return address

    def press(self, status):
        """The state of the first controller, when the game stands at PADRead."""
        for number, word in enumerate(struct.unpack(">3I", status), 4):
            self.set_register(number, word)

    def until(self, address, buttons):
        """Runs to an address that has a stop, with these buttons."""
        while True:
            where = self.go()
            if where == PAD_READ:
                self.press(buttons)
            if where == address:
                return


def read_start(scene):
    """Where the scene begins: "x y z degrees" of his feet in start.txt; without it, the start of the level."""
    file = scene / "start.txt"
    if not file.exists():
        return None
    values = [float(part) for part in file.read_text(encoding="utf-8").split()]
    if len(values) != 4:
        sys.exit("ERROR: {} must hold x y z degrees".format(file))
    return values


def read_settle(scene):
    """How many seconds he stands there before the scene begins: 2, or what settle.txt says; 0 for a scene that begins in the air."""
    file = scene / "settle.txt"
    return float(file.read_text(encoding="utf-8")) if file.exists() else 2.0


def before(scene):
    """What is pressed in that time, in both games: the camera goes behind him, because "forward" is away from the camera."""
    return [(0.1, 0.2, "behind", 1.0)] if read_settle(scene) >= 1 else []


# ----- Recording -----

def read_watched(scene):
    """The names of the objects whose places the scene follows: those of watch.txt, as the level's list of objects has them."""
    file = scene / "watch.txt"
    return file.read_text(encoding="utf-8").split() if file.exists() else []


def find_actor(game, player, name):
    """The actor with this name in the level of Vexx, or 0: one that was taken or destroyed is no longer in the list of names."""
    tree = game.word(game.word(player + LEVEL_OF_ACTOR) + ACTORS_OF_LEVEL)
    text = game.spare(name.encode() + b"\0")
    result = text + 256
    game.write(result, b"\0\0\0\0")
    game.call(FIRST_ACTOR_BY_NAME, result, tree, text)  # it gives a small object back, so the first argument is where to put it
    actor = game.word(result)
    return actor if actor and game.read(actor + IS_ACTIVE, 1) != b"\0" else 0


def places(game, player, names):
    """The columns of a line of the file of objects: the place of each, or "-" three times for one that is gone."""
    text = ""
    for name in names:
        actor = find_actor(game, player, name)
        text += "\t{:.4f}\t{:.4f}\t{:.4f}".format(*struct.unpack(">3f", game.read(actor + PLACE, 12))) if actor else "\t-\t-\t-"
    return text


def state(debugger, player):
    """What the trace needs of Vexx: his place, speed, yaw, lean, health, whether he stands, and the number of his mode."""
    body = debugger.read(player + PLACE, ON_GROUND + 4 - PLACE)  # in one piece, because each question costs time
    take = lambda offset, form: struct.unpack_from(">" + form, body, offset - PLACE)
    place = take(PLACE, "3f")
    is_quaternion, x, y, z, w, pitch, yaw, _ = take(ROTATION, "i7f")
    if is_quaternion:  # the angles are old then
        yaw = math.atan2(2 * (w * y + x * z), 1 - 2 * (x * x + y * y))
        pitch = math.asin(max(-1.0, min(1.0, 2 * (w * x - y * z))))
    physics, mode, health = take(PHYSICS, "I")[0], take(MODE, "I")[0], take(HEALTH, "I")[0]
    is_memory = lambda pointer: 0x80000000 <= pointer < 0x81800000
    if not (is_memory(physics) or physics == 0) or not (is_memory(health) or health == 0):
        return None  # this stop was not in the update of the player
    speed = struct.unpack(">3f", debugger.read(physics + 28, 12)) if physics else (0.0, 0.0, 0.0)
    # While a link holds him in a mode of its own (open_doors), this is no pointer into the memory: there is no number then.
    mode = struct.unpack(">i", debugger.read(mode, 4))[0] if 0x80000000 <= mode < 0x81800000 else -1 if mode else 0
    health = struct.unpack(">f", debugger.read(health + 4, 4))[0] if health else 0.0
    ground = take(ON_GROUND, "i")[0]
    return (place[0], place[1] - SOLE, place[2]), speed, yaw, pitch, health, ground, mode


def record(game, scene):
    level = (scene / "level.txt").read_text(encoding="utf-8").strip().lower()
    begin = time.time()
    script, start = read_script(scene / "input.txt"), read_start(scene)
    idle = pad_status([], 0)
    game.until(PAD_READ, idle)
    names = game.spare(level.encode() + b"\0\0")
    game.call(RESTART_LEVEL, game.word(GAME), names, names + len(level) + 1)
    for _ in range(100):
        game.until(UPDATE_PLAYER, idle)
        if level in game.levels():
            break
    else:
        sys.exit("ERROR: {} did not load, the levels are {}".format(level, game.levels()))
    player = game.register(3)
    if game.word(player + VTABLE) != PLAYER_VTABLE:
        sys.exit("ERROR: this is not the player of GJXP51. Is it the full release disc of the GameCube?")
    if start:
        game.call(SET_POSITION, player, game.spare(struct.pack(">3f", start[0], start[1] + SOLE, start[2])))
        game.write(player + ROTATION, struct.pack(">i7f", 0, 0, 0, 0, 1, 0, math.radians(start[3]), 0))
    watched = read_watched(scene)
    for name in watched:
        if not find_actor(game, player, name):
            sys.exit("ERROR: {} has no object with the name {}".format(scene.name, name))
    health = game.word(player + HEALTH)
    game.write(health + 4, game.read(health + 8, 4))  # full, whatever the scene before has cost him
    settle, early = read_settle(scene), before(scene)
    for frame in range(round(settle / STEP)):
        game.until(UPDATE_PLAYER, pad_status(early, (frame + 1) * STEP))
    seconds = max([line[1] for line in script], default=0) + AFTER
    lines = ["l original"]
    objects = ["time" + "".join("\t{0}.x\t{0}.y\t{0}.z".format(name) for name in watched)]
    camera = game.call(GET_CAMERA, player)[0]
    for frame in range(int(seconds / STEP)):
        # The game stops before it updates him, so what a frame has done shows at the next stop.
        # The buttons that it gets on the way there are for the frame after it.
        now = frame * STEP
        view = game.call(STICK_ANGLE, camera)[1]  # what the next update takes for the stick
        game.until(UPDATE_PLAYER, pad_status(script, now + STEP))
        now_state = state(game, player)
        if now_state is None:  # seen in a scene of the level (the doors of world3_ext): the line before is kept
            print("{}: no state of the player at {:.2f} s, register 3 is {:08X}".format(scene.name, now, game.register(3)), flush=True)
            lines.append("{:.4f}".format(now) + lines[-1][lines[-1].index("\t"):] if len(lines) > 1 else lines[-1])
            continue
        (x, y, z), (vx, vy, vz), yaw, lean, health, ground, mode = now_state
        lines.append("{:.4f}\t{:.4f}\t{:.4f}\t{:.4f}\t{:.4f}\t{:.4f}\t{:.4f}\t{:.4f}\t{:.4f}\t{:.4f}\t{:.2f}\t{}\t{}".format(
            now, x, y, z, vx, vy, vz, math.remainder(yaw, 2 * math.pi), lean, math.remainder(view, 2 * math.pi), health, 1 if ground else 0, MODES.get(mode, "mode_{}".format(mode))))
        if watched:
            objects.append("{:.4f}".format(now) + places(game, player, watched))
    (scene / "original.tsv").write_text("\n".join(lines) + "\n", encoding="utf-8")
    if watched:
        (scene / "original_objects.tsv").write_text("\n".join(objects) + "\n", encoding="utf-8")
    print("{}: {} frames ({:.0f} s)".format(scene.name, len(lines) - 1, time.time() - begin), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("disc", type=pathlib.Path)
    parser.add_argument("scenes", nargs="+", type=pathlib.Path)
    parser.add_argument("--port", default=2345, type=int)
    options = parser.parse_args()
    begin = time.time()
    signal.signal(signal.SIGTERM, lambda *_: sys.exit("ERROR: stopped"))  # so that Dolphin is closed too
    dolphin = start_dolphin(options.disc, options.port)
    try:
        game = Game("127.0.0.1", options.port)
        print("The game runs ({:.0f} s)".format(time.time() - begin), flush=True)
        for scene in options.scenes:
            record(game, scene)
    finally:
        subprocess.run(["kill", str(dolphin)], check=False)
    return 0


if __name__ == "__main__":
    sys.exit(main())
