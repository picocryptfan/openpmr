# SPDX-License-Identifier: GPL-3.0-or-later
"""Keeps each JS8 message whole for listen.py --keep-messages: one JSON line each in messages-YYYY-MM-DD.jsonl (UTC), on
this computer only, packed to .jsonl.gz once the day is over.

A line goes out in one write, so a crash here can break the last line only: read() skips it, and the next line starts on
a line of its own. Nothing waits for the disk (the radio closes a link left alone for 5 s), so a power cut also loses
what the system hadn't written yet. Under the free-space floor, or when a write fails, the keeping stops and says so;
the listening doesn't."""
import gzip
import json
import os
import re
import shutil
import threading
import zlib

DAY_FILE = re.compile(r'messages-(\d{4}-\d\d-\d\d)\.jsonl')


def read(path):
    """the messages of one file, packed or not; a line a crash broke is left out"""
    with (gzip.open if path.endswith('.gz') else open)(path, 'rb') as f:
        for line in f:
            try:
                yield json.loads(line)
            except ValueError:
                pass


def pack(path):
    """path to path.gz, whole or not at all; a different .gz already there leaves both"""
    with open(path, 'rb') as f:
        data = f.read()
    if os.path.exists(path + '.gz'):
        with gzip.open(path + '.gz', 'rb') as f:
            if f.read() == data:
                os.remove(path)             # packed before a crash, only not removed
        return
    with open(path + '.gz.new', 'wb') as f:
        f.write(gzip.compress(data))
        f.flush()
        os.fsync(f.fileno())
    os.replace(path + '.gz.new', path + '.gz')
    os.remove(path)


class Keeper:
    def __init__(self, out, floor, say):
        self.out, self.floor, self.say = out, floor, say        # floor: bytes that stay free on the disk
        self.fd = self.day = self.packing = None
        self.stopped = False

    def add(self, day, message):
        """False when it could not be kept"""
        if self.stopped:
            return False
        try:
            if shutil.disk_usage(self.out).free < self.floor:
                return self.stop('under %.1f GB are free' % (self.floor / 1e9))
            if day != self.day:
                self.open(day)
            line = json.dumps(message, ensure_ascii=False, separators=(',', ':')).encode('utf-8', 'replace') + b'\n'
            if os.write(self.fd, line) != len(line):
                return self.stop('the disk took part of a line')
        except OSError as e:
            return self.stop(e.strerror)
        return True

    def stop(self, why):
        self.stopped = True
        self.close_file()                   # opened anew when it goes on, which mends a broken last line
        self.say('messages are not kept for now: %s; still listening and counting' % why)
        return False

    def look_again(self):
        """every hour: there may be room again"""
        self.stopped = False

    def open(self, day):
        self.close_file()
        self.fd = os.open(os.path.join(self.out, 'messages-%s.jsonl' % day), os.O_RDWR | os.O_APPEND | os.O_CREAT, 0o600)
        self.day, size = day, os.fstat(self.fd).st_size
        if size and os.pread(self.fd, 1, size - 1) != b'\n':
            os.write(self.fd, b'\n')
        if not self.packing or not self.packing.is_alive():     # beside the listening: a day may take seconds
            self.packing = threading.Thread(target=self.pack_days, args=(day,))
            self.packing.start()

    def pack_days(self, today):
        for name in sorted(os.listdir(self.out)):
            m = DAY_FILE.fullmatch(name)
            if m and m[1] < today:
                try:
                    pack(os.path.join(self.out, name))
                except (OSError, EOFError, zlib.error):
                    pass                    # it stays as it is, and is tried again with the next file opened

    def close_file(self):
        if self.fd is not None:
            os.close(self.fd)
        self.fd = self.day = None

    def close(self):
        self.close_file()
        if self.packing:
            self.packing.join()
