// Bootstrap Icons (react-bootstrap-icons). One place to pick them by name, so pages stay short.
import {
  ArrowClockwise, ArrowCounterclockwise, ArrowLeft, Alarm, BellFill, CardList, Cassette, Chat, Controller, EmojiSmile, HandIndexThumb,
  HeartFill, Image, Lock, MusicNoteBeamed, PauseFill, PlayFill, Plus, Power, Robot, SkipEndFill, SkipStartFill,
  StopFill, Stopwatch, VolumeMuteFill, VolumeUpFill, XLg, Download, Gear, Phone, Wifi, Mic, Moon, Sun, Trophy, Key, Broadcast,
  StarFill, CircleFill, Heart, Diamond, ExclamationTriangleFill, Circle, Share, ThreeDotsVertical, Check2, Sliders, QuestionCircle, Send, ListUl, Joystick, Unlock, Lightning
} from 'react-bootstrap-icons';

const ICONS = {
  repeat: ArrowClockwise, reset: ArrowCounterclockwise, back: ArrowLeft, alarm: Alarm, bell: BellFill, list: ListUl, widgets: CardList,
  radio: Broadcast, chat: Chat, game: Controller, face: EmojiSmile, pat: HandIndexThumb, heartfill: HeartFill, picture: Image, lock: Lock,
  unlock: Unlock, music: MusicNoteBeamed, pause: PauseFill, play: PlayFill, plus: Plus, power: Power, robot: Robot,
  next: SkipEndFill, prev: SkipStartFill, stop: StopFill, timer: Stopwatch, mute: VolumeMuteFill, sound: VolumeUpFill,
  close: XLg, install: Download, settings: Gear, phone: Phone, wifi: Wifi, mic: Mic, moon: Moon, sun: Sun, trophy: Trophy, key: Key,
  'star-fill': StarFill, 'circle-fill': CircleFill, heart: Heart, diamond: Diamond, alert: ExclamationTriangleFill, dot: Circle, share: Share, menu: ThreeDotsVertical, check: Check2, sliders: Sliders, help: QuestionCircle, send: Send, joystick: Joystick, cassette: Cassette, bolt: Lightning
};

export function Icon({ name, size = '1em', className }) {
  const Component = ICONS[name];
  return Component ? <Component size={size} className={className} aria-hidden="true" focusable="false"/> : null;
}
