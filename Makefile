# Build BestEdit.
#
#     make          Build build/BestEdit.app
#     make check    Format and fix sources, then lint and typecheck both clients
#     make test     Build and run the tests of the portable code
#     make uitest   Build a test copy of the application and have it
#                   exercise its own user interface
#     make rtftest  Run every RTF file on this computer through the
#                   editor and report what does not survive
#     make run      Build and launch the application
#     make install  Copy the application into /Applications
#     make clean    Delete everything that was built
#
.SILENT:

CC      = cc
CFLAGS  = -std=c99 -O2 -Wall -Wextra -Isrc
LIBS    = -framework Cocoa -lsqlite3 -lobjc

BUILD   = build
APP     = $(BUILD)/BestEdit.app
EXE     = $(APP)/Contents/MacOS/BestEdit
ICON    = $(APP)/Contents/Resources/BestEdit.icns

# Source that is portable C, and source that needs macOS.
CORE    = src/wordcount.c src/util.c src/stats.c src/rtfrepair.c
MAC     = src/main.c src/menu.c src/doc.c src/docfile.c src/editor.c src/statswin.c \
          src/chart.c src/chartheader.c src/cocoa.c src/timer.c
HDR     = src/bestedit.h src/cocoa.h src/editor.h src/chart.h
UNIT    = test/betest.c test/statstest.c

all: $(APP)

$(APP): $(EXE) $(APP)/Contents/Info.plist $(ICON)
	codesign --force --sign - $(APP)
	touch $(APP)

# The application icon is drawn by a program, tools/mkicon.c, and then
# packed into an .icns file.
$(BUILD)/mkicon: tools/mkicon.c
	mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $(BUILD)/mkicon tools/mkicon.c \
	    -framework CoreGraphics -framework ImageIO -framework CoreFoundation

$(BUILD)/BestEdit.icns: $(BUILD)/mkicon
	rm -rf $(BUILD)/BestEdit.iconset
	mkdir -p $(BUILD)/BestEdit.iconset
	$(BUILD)/mkicon $(BUILD)/BestEdit.iconset
	iconutil -c icns -o $(BUILD)/BestEdit.icns $(BUILD)/BestEdit.iconset

$(ICON): $(BUILD)/BestEdit.icns
	mkdir -p $(APP)/Contents/Resources
	cp $(BUILD)/BestEdit.icns $(ICON)

$(EXE): $(CORE) $(MAC) $(HDR)
	mkdir -p $(APP)/Contents/MacOS
	$(CC) $(CFLAGS) -o $(EXE) $(CORE) $(MAC) $(LIBS)

$(APP)/Contents/Info.plist: Info.plist
	mkdir -p $(APP)/Contents
	cp Info.plist $(APP)/Contents/Info.plist

$(BUILD)/betest: $(UNIT) test/testcheck.h $(CORE) src/bestedit.h
	mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $(BUILD)/betest $(UNIT) $(CORE) -lsqlite3

test: $(BUILD)/betest
	$(BUILD)/betest $(BUILD)/test.db

# The test copy of the application.  It includes the files in test/ and
# has its own bundle identifier, so that it does not disturb the
# preferences of the real one.
TESTAPP = $(BUILD)/uitest/BestEdit.app
TESTEXE = $(TESTAPP)/Contents/MacOS/BestEdit
TESTSRC = test/uitest.c test/uieditor.c test/rtftest.c test/rtfcompare.c test/rtfparagraph.c
TESTHDR = test/uieditor.h test/rtfcompare.h

$(TESTEXE): $(CORE) $(MAC) $(HDR) $(TESTSRC) $(TESTHDR) Info.plist $(BUILD)/BestEdit.icns
	rm -rf $(BUILD)/uitest
	mkdir -p $(TESTAPP)/Contents/MacOS $(TESTAPP)/Contents/Resources
	cp $(BUILD)/BestEdit.icns $(TESTAPP)/Contents/Resources/BestEdit.icns
	sed 's/com.bestedit.BestEdit/com.bestedit.BestEditTest/' Info.plist \
	    > $(TESTAPP)/Contents/Info.plist
	$(CC) $(CFLAGS) -DBE_TEST -o $(TESTEXE) $(CORE) $(MAC) $(TESTSRC) $(LIBS)

# The user interface test.  The application drives itself, using a
# scratch statistics database.  Pictures of its windows are left in
# build/uitest.
uitest: $(TESTEXE)
	rm -f $(BUILD)/uitest/stats.db*
	BESTEDIT_DB=$(abspath $(BUILD))/uitest/stats.db \
	BESTEDIT_UITEST=$(abspath $(BUILD))/uitest \
	BESTEDIT_TESTDATA=$(abspath test/data) \
	    $(TESTEXE) -ApplePersistenceIgnoreState YES

# The RTF test.  Every RTF file on this computer that locate or
# Spotlight knows about is opened, displayed, saved, and read back, in
# memory, and the results are summarized.  The files are only read.
# RTFLIST can be set to a file that lists the files to test, one per
# line.
RTFLIST = $(BUILD)/rtftest/list.txt

$(BUILD)/rtftest/list.txt:
	mkdir -p $(BUILD)/rtftest
	(locate '*.rtf'; mdfind 'kMDItemFSName == "*.rtf"c') 2>/dev/null \
	    | grep -v '^$(CURDIR)/$(BUILD)/' | sort -u > $@

rtftest: $(TESTEXE) $(RTFLIST)
	mkdir -p $(BUILD)/rtftest/text
	BESTEDIT_DB=$(abspath $(BUILD))/rtftest/stats.db \
	BESTEDIT_RTFTEST=$(RTFLIST) \
	BESTEDIT_RTFDUMP=$(abspath $(BUILD))/rtftest/text \
	    $(TESTEXE) -ApplePersistenceIgnoreState YES \
	    > $(BUILD)/rtftest/result.tsv
	python3 -BEs test/rtfreport.py $(BUILD)/rtftest/result.tsv \
	    $(BUILD)/rtftest/text

run: $(APP)
	open $(APP)

install: $(APP)
	rm -rf /Applications/BestEdit.app
	cp -R $(APP) /Applications/BestEdit.app

clean:
	rm -rf $(BUILD)

# Keep the write passes and the read-only checks ordered, even with make -j.
check:
	$(MAKE) format
	$(MAKE) lint
	$(MAKE) typecheck
	echo "Checks passed."

C_SOURCES = $(wildcard src/*.c test/*.c tools/*.c)
C_FILES = find src test tools \( -name '*.c' -o -name '*.h' \)
RUFF = uvx --from ruff==0.17.1 ruff --quiet

# Finish lint rewrites before formatting the resulting code.
format:
	swiftlint lint --fix --quiet --no-cache
	$(RUFF) check --fix-only test tools
	$(C_FILES) -exec clang-format -i {} +
	xcrun swift-format format --recursive --in-place ios
	$(RUFF) format test tools

lint:
	find src test tools ios -type f \( -name '*.c' -o -name '*.h' -o -name '*.py' -o -name '*.swift' \) \
	    -exec python3 tools/check_file_length.py {} +
	$(C_FILES) -exec clang-format --dry-run --Werror {} +
	$(RUFF) format --check test tools
	$(RUFF) check test tools
	swiftlint lint --strict --quiet --no-cache
	xcrun swift-format lint --strict --recursive ios
	uvx --from lizard==1.26.1 lizard -l cpp -l python -C 15 -T nloc=60 -w src test tools
	xcrun clang --analyze -Xanalyzer -analyzer-werror -Xanalyzer -analyzer-output=text \
	    $(CFLAGS) -DBE_TEST $(C_SOURCES)

typecheck: SHELL := /bin/bash
typecheck:
	$(CC) $(CFLAGS) -Werror -fsyntax-only $(CORE) $(MAC)
	$(CC) $(CFLAGS) -Werror -DBE_TEST -fsyntax-only $(C_SOURCES)
	set -o pipefail; uvx --from ty==0.0.114 ty check --output-format concise test tools \
	    | sed '/^All checks passed!$$/d'
	# Xcode logs missing OS metadata for the generic simulator even on successful builds.
	set -o pipefail; xcodebuild -quiet -project ios/BestEdit.xcodeproj -scheme BestEdit \
	    -destination 'generic/platform=iOS Simulator' -derivedDataPath "$(BUILD)/check/ios" \
	    CODE_SIGNING_ALLOWED=NO SWIFT_TREAT_WARNINGS_AS_ERRORS=YES GCC_TREAT_WARNINGS_AS_ERRORS=YES build-for-testing \
	    2>&1 | sed '/\[MT\] IDESchemeActionsInvocationRecord: Device <DVTiOSDeviceSimulatorPlaceholder: .*is missing operatingSystemVersion, operatingSystemVersionWithBuildNumber\.$$/d'

.PHONY: all check format lint typecheck test uitest rtftest run install clean
