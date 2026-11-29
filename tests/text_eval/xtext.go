// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.

// The existing consumer vendors only x/text/width. Do not imply segmentation,
// normalization, case folding, shaping, or layout that it does not provide.
package main

import (
	"bufio"
	"bytes"
	"encoding/hex"
	"encoding/json"
	"flag"
	"fmt"
	"os"
	"runtime"
	"strconv"
	"strings"
	"syscall"
	"time"
	"unicode/utf8"

	"golang.org/x/text/width"
)

type textCase struct {
	id      string
	text    []byte
	scalars int
}

func fatal(err error) {
	fmt.Fprintln(os.Stderr, err)
	os.Exit(2)
}

func bounded(text string, low, high int) int {
	value, err := strconv.Atoi(text)
	if err != nil || value < low || value > high {
		fatal(fmt.Errorf("invalid integer %q", text))
	}
	return value
}

func cpu() float64 {
	var usage syscall.Rusage
	if err := syscall.Getrusage(syscall.RUSAGE_SELF, &usage); err != nil {
		fatal(err)
	}
	return float64(usage.Utime.Sec+usage.Stime.Sec) + float64(usage.Utime.Usec+usage.Stime.Usec)/1e6
}

func main() {
	start := time.Now()
	backend := flag.String("backend", "xtext", "must be xtext")
	path := flag.String("workload", "tests/text_eval/workload.tsv", "finite common workload")
	iterations := flag.Int("iterations", 100, "1..100000")
	flag.Parse()
	if *backend != "xtext" || *iterations < 1 || *iterations > 100000 || flag.NArg() != 0 {
		fatal(fmt.Errorf("invalid options"))
	}
	file, err := os.Open(*path)
	if err != nil {
		fatal(err)
	}
	var cases []textCase
	scanner := bufio.NewScanner(file)
	for scanner.Scan() {
		line := scanner.Text()
		if line == "" || strings.HasPrefix(line, "#") {
			continue
		}
		fields := strings.Split(line, "\t")
		if len(fields) != 7 || len(cases) == 32 {
			fatal(fmt.Errorf("invalid workload"))
		}
		unit, err := hex.DecodeString(fields[1])
		if err != nil || len(unit) == 0 || bytes.IndexByte(unit, 0) >= 0 {
			fatal(fmt.Errorf("invalid hex"))
		}
		repeat := bounded(fields[2], 1, 8192)
		if len(unit) > 8192/repeat {
			fatal(fmt.Errorf("oversize workload"))
		}
		text := bytes.Repeat(unit, repeat)
		scalars := bounded(fields[3], 0, 8192)
		bounded(fields[4], -1, 8192)
		valid := bounded(fields[5], 0, 1) == 1
		if utf8.RuneCount(text) != scalars || utf8.Valid(text) != valid {
			fatal(fmt.Errorf("workload expectation failed: %s", fields[0]))
		}
		cases = append(cases, textCase{fields[0], text, scalars})
	}
	if err := scanner.Err(); err != nil {
		fatal(err)
	}
	file.Close()
	if len(cases) == 0 {
		fatal(fmt.Errorf("empty workload"))
	}
	results := make([]map[string]any, len(cases))
	setup := time.Since(start).Seconds()
	startCPU, startWall := cpu(), time.Now()
	for repeat := 0; repeat < *iterations; repeat++ {
		for i, item := range cases {
			count, lastByte, wide := 0, 0, 0
			for offset := 0; offset < len(item.text); {
				r, size := utf8.DecodeRune(item.text[offset:])
				kind := width.LookupRune(r).Kind()
				if kind == width.EastAsianWide || kind == width.EastAsianFullwidth {
					wide++
				}
				lastByte = offset
				offset += size
				count++
			}
			results[i] = map[string]any{"type": "case", "backend": "xtext", "id": item.id,
				"bytes": len(item.text), "scalars": count, "valid_utf8": utf8.Valid(item.text),
				"carets": count + 1, "edit_backspace_byte": lastByte, "boundary_ok": count == item.scalars,
				"graphemes": nil, "glyphs": nil, "width_px": nil, "wrap_lines": nil,
				"ellipsized": nil, "hit_byte": nil, "normalized_bytes": nil, "folded_bytes": nil,
				"east_asian_wide_scalars": wide, "width_folded_bytes": len(width.Fold.Bytes(item.text))}
		}
	}
	runWall, runCPU := time.Since(startWall).Seconds(), cpu()-startCPU
	encoder := json.NewEncoder(os.Stdout)
	for _, result := range results {
		if err := encoder.Encode(result); err != nil {
			fatal(err)
		}
	}
	var usage syscall.Rusage
	if err := syscall.Getrusage(syscall.RUSAGE_SELF, &usage); err != nil {
		fatal(err)
	}
	rss := int64(usage.Maxrss)
	if runtime.GOOS != "darwin" {
		rss *= 1024
	}
	if err := encoder.Encode(map[string]any{"type": "summary", "backend": "xtext",
		"version":   "vendored golang.org/x/text v0.9.0; width Unicode " + width.UnicodeVersion,
		"toolchain": runtime.Version(), "iterations": *iterations, "cases": len(cases),
		"setup_wall_s": setup, "run_wall_s": runWall, "run_cpu_s": runCPU, "peak_rss_bytes": rss,
		"loaded_objects": nil}); err != nil {
		fatal(err)
	}
}
