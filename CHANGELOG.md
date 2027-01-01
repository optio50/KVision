# Changelog

All notable changes to this project will be documented in this file.

## [Unreleased]

### Removed
* **YOLO26n live boxes.** The light blue boxes, the blue corner dot, and the right-click YOLO26n Boxes row are gone. The installer no longer asks to install them. Detection events still scores a saved picture with YOLO26n. The Yes percentage and the word on a reclassified picture stay.

### Added
* **An asked picture still comes from the recording after KVision opens.** The live picture is saved at the event. When that camera has a recording, the recorded second replaces it about a minute later. Opening KVision during that wait does not leave the live picture in its place. A camera with no recording keeps the live picture.
* **Action from another camera shows which zones are on.** Line crossing, intrusion, region entrance, and region exit list the zones that are on, under the name. Those numbers are drawn in the event's color. A zone that is off is dim, and it can still be ticked. The list is read from the camera or the recorder, the same place that row's events come from. Until the read answers, the four numbers look as they do now.
* **Camera settings names the detection zones.** Motion, intrusion, line crossing, region entrance, and region exit each name the zones that are switched on or drawn. A motion grid with no numbered zones says whether any squares are set. The camera is not changed.
* **A phone sees the Phone / Tablet layouts.** Layouts in the group Phone / Tablet are the ones a phone can choose. Open this computer's address on port 8787. The page lists that group. Play shows any layout in the group, as one picture. The wall stays on the layout it was showing. A layout that is not on the screen is opened for the phone only, and those cameras close when the phone leaves. Pinch the picture to zoom. Tap twice to fit it again. The picture starts when the phone connects and stops when it leaves. Camera addresses and passwords stay on this computer. The phone picture does not play sound, move a camera, or open detection on its own.
* **Enhance shows how far Upscayl has got.** While a picture is enhancing, a bar beside Standard, High fidelity, and Fast fills with the percentage. Enhancing stays on the picture. The detection picture and Recent detections both show it.
* **AI search can show pictures like one you choose.** Right-click a picture in AI search and choose Show more like this. The pictures already described in the same days are listed closest first. The picture you chose stays at the top. Smart search is unchanged. It does not ask the picture service to describe new pictures.
* **A recorder channel can show the recorder's own VCA lines.** Right-click the tile, VCA, VCA line source, and choose Camera or Recorder. One is drawn at a time. Camera is the live rules. Recorder is the smart detection saved on the recorder. A camera that is not on a recorder has no choice. The choice is remembered for that channel.
* **A scored tracking visit drops empty pictures.** Each snapshot from that visit is scored. The row keeps the score that named it. A snapshot with no target is deleted once the visit has a scored picture, so it is not shown on the row and does not count toward the picture limit. A visit where no picture scores keeps its pictures.
* **A picture rule reads the NVR's recording.** When the rule names a channel on a recorder, the frames come from that channel's recording on the recorder. Every channel is read that way. A camera named on its own address is still read from that camera. The live picture is taken at the event. The recording is read about a minute later and tried again until that second is about three minutes old. Frames from the recording replace the live picture. If the recording still has no frame, the live picture stays. The time on that request is the recorder's local clock. A camera with no recording still gets a live picture.
* **A reclassified detection shows its score.** Detection events puts that score beside Yes, as a percentage. A line saved before the score was kept still says Yes. The saved word stays reclassified, and older lines are not rewritten.
* **A tile with VCA target boxes on shows a small green dot.** The dot stays tight in the top-left corner, including when nothing is tracked.
* **A VCA target box has a quiet name.** The word sits on the box in the same thin green, and in the same thin red while that target sets off a rule. It says Human, Vehicle, or Target. A camera that can tell an animal also says Animal. Playback draws the same name. There is no filled label. The camera is not changed.
* **Camera settings shows the live view connection number.** Device lists how many live views the camera is set to allow, and the highest number that camera will accept. All cameras shows the same figure. The camera is not changed.
* **The playback timeline sits under the picture.** The bar is a little taller. The picture fits in the space above it.
* **The timeline note says the tall marks are from the NVR.** When a detection-log mark is on the bar, the note reads "tall = from the NVR".
* **Recent detections keeps a scrollbar.** The list shows a bar when there is more to see. Page Up and Page Down move one page. Home and End move to the top and the bottom.
* **kvision removes one picture tool.** `--remove-upscayl`, `--remove-picture`, and `--remove-other` run the installer for that tool and do not open the window. `kvision --help` lists each one on its own line.
* **Removing a recorder asks once.** The trash can still asks if you are sure. Accepting that removes the recorder. The second warning is gone.
* **A missing picture search names AI search.** The Picture tools row and the installer say AI search stays off until natural language picture search is installed. Smart search stays available.
* **The KVision update keeps one build line.** The percentage on that line climbs as the build moves forward. A carriage return rewrites the line being written. A note, a warning, and the finish line stay.
* **Recent detections can save the view in the window.** The event picture has the camera button. It saves the part of the picture on screen, at that picture's own size, in the snapshot folder. An enhanced picture is kept at the enhanced size, and the snapshot uses that. Stretching the window does not change the size. Zoom keeps the part that is on screen. A picture already enhanced was fitted to the window, so enhance it again. The camera's picture is left as it is.
* **A picture rule takes its snapshot from the recording.** An event that stays Other opens at that event's own second and keeps one frame. An event named Human, Vehicle, or Animal opens one second before the event and keeps four frames, from that full second through just before the event. They show on that event. A camera with no recording still gets a live picture. One visit still asks each camera once. A warning sound and a flashing light are unchanged.
* **A picture rule takes one snapshot per camera.** The first matching event asks each snapshot camera once. Another event on that same rule does not ask that camera again until the visit has been quiet for 10 seconds. A second snapshot camera still gets its own picture, and that request is sent without waiting for the first picture to come back. A warning sound and a flashing light are unchanged. A different rule can still ask the same camera.
* **Settings can update KVision to master.** Update KVision is on the left of the settings window. It switches to master, downloads the latest files, and builds. The terminal output opens in its own window while the files are gathered and while it builds. Close KVision and open it again when it finishes. A folder with local changes is left as it is. When a package is missing, a dialog asks for the password.
* **A picture rule can name the zone.** Beside line crossing, intrusion, region entrance, and region exit are four boxes, for zones 1 to 4. The boxes line up in columns. A ticked box asks only when the event names that zone. No box ticked still means every zone, and a saved rule is unchanged.
* **A lone Human on the target box is dropped.** When the box scores Human and the whole picture contains no person, vehicle, or animal, the picture stays Other. A person, a vehicle, or an animal anywhere in the whole picture keeps that Human tag. A Vehicle or Animal tag from the box is kept.
* **The "Other" picture detector uses YOLO.** It scores with the compact Ultralytics YOLO26n model. A person is Human. A bicycle, car, motorcycle, airplane, bus, train, truck, or boat is Vehicle. A bird, cat, dog, horse, sheep, cow, elephant, bear, zebra, or giraffe is Animal. Anything else stays Other. A stored tag still needs a score of 0.20 or higher.
* **A panoramic recording opens maximized.** The archive window no longer shrinks to the height of that short picture. The title bar and the border stay. A normal camera still sizes the window to its picture.
* **Recent detections says to double-click a row.** Under the note about cameras left out of the list, a line says to double-click the row to play the video.
* **Recent detections can play another camera at the same moment.** Each row has Play this event on another camera on the right, above the play mark. A camera on a recorder is listed as the recorder name, the channel, then the camera name. Choosing one plays that camera from 10 seconds before the event.
* **A new recorder is checked on the three services KVision uses.** Connect & Discover, and Save & Update, check the SDK login, the web page, and RTSP. When one does not answer, a warning names it and says which switch to turn on. A refused password is reported as a password. Enhanced SDK Service is the encrypted SDK, and KVision does not use it.
* **The main toolbar opens playback.** A play button opens the playback screen, sized for the timeline controls, with no camera selected.
* **Each picture tool can be removed on its own.** Settings, Detection, Picture tools puts each tool on one row: the name, then Install or Update, and Remove when that tool is installed. Each button changes only that tool. KVision, settings, and saved pictures stay. When a file needs administrator permission, that screen asks for the password in a dialog. From a terminal, `./install.sh --remove-upscayl`, `--remove-picture`, or `--remove-other` asks for the password at the prompt.
* **The PTZ pad steps to the previous and next preset.** Below Go and Save, < and > go to the previous and next preset stored on that camera. A named preset is announced by its name. From the last, > goes to the first, and from the first, < goes to the last.
* **The PTZ pad lists presets stored on the camera.** A menu button to the left of the preset box lists up to 30 presets. A preset with a name shows that name. A preset without a name shows its number. Choosing one goes there.
* **Saved pictures can be searched on their own.** Smart search has Saved pictures. It looks through every saved picture that already has a description. Cameras, days, and tags are not used, and a recorder is not asked. The closest pictures come first.
* **Saved pictures are described through the day.** Every 15 minutes KVision describes up to 200 event pictures that are still waiting, newest first, and drops descriptions for pictures that are gone. The first pass is about a minute after the program starts. There is no 3:00 run. Update Index still describes the whole folder, newest first. It does not ask a recorder. AI search Find shows the pictures already described, then describes up to 200 pictures the chosen days are still missing, newest first, and stops. A line under the list gives the count and the times of pictures in those days that are not in the search yet. Find says Find again when those pictures are described, and it does not stay on Finding while a pass that was waiting then runs. A search of earlier days does not describe new pictures and does not show that line. While a pass runs, the terminal prints one line every thirty seconds, and that line says which picture it is on. A problem is printed when it happens.
* **The event picture no longer sits on a detection row.** It opens with its bottom edge at the bottom of Detection events, so a list row does not show under the photo as if it described that picture.
* **A picture the "Other" detector reclassifies is marked YOLO26n.** Detection events has that column between Camera and Address, and the cell says Yes. Smart search and AI search put YOLO26n on the picture's line. A picture the camera already named, or one that stays Other, is left blank.
* **A picture the camera calls "Other" is sorted when the detector is installed.** The detection log is written after the score. Human, Vehicle, or Animal is stored when the detector is sure. Otherwise the line stays "Other". A very small target box is scored on a wider piece of the picture around it, and the whole picture is scored if that piece stays Other. A picture the camera already called human, vehicle, or animal is not scored.
* **Settings can install a picture tool that was declined.** Under Picture tools, Install extras shows one Install button for each missing tool. Installing one does not install the others. If Python's virtual environment is missing, the install names the python3-venv package. From Settings it cannot ask for a password, so it tells you the command and removes a half-made folder.
* **Settings updates each picture tool on its own.** Update Upscayl, Update natural language picture search, and Update the "Other" picture detector each update only that tool, and only when it is already installed. An update does not install a missing tool.
* **The installer offers Upscayl, natural language picture search, and the "Other" picture detector.** After KVision is installed, each missing tool is named. The detector is offered so pictures are not left labeled "Other". Answering yes installs the missing ones and starts natural language picture search on this computer only. A no, or a run that cannot ask, leaves them for Settings. A failed install prints the manual steps. Cameras are unaffected.
* **Smart search keeps picture descriptions until the window closes.** The first Find describes each picture. A later sentence uses those descriptions, so the pictures are not described again. Closing Smart search drops them. The words are not part of the descriptions.
* **Smart search can rank the pictures it already found.** Type a few words and press Find. The closest pictures come first, and the rest stay in the list. The recorder search is unchanged.
* **The installer warns when Upscayl is missing.** Detection picture enhancement will not be available until `upscayl-bin` and the Standard model are installed. The installer says where to put them and does not download Upscayl. Cameras are unaffected.
* **The top bar lists recent detections.** A clock button opens the newest detections from every camera, twenty at a time. Each row shows a small picture when one was kept, and the list scrolls. The row you click stays highlighted until you click another. **Show** picks 10, 20, 25, 50, 100 or 200, and the list is read once for that choice. The picture has older and newer buttons, and the highlighted row follows them. Double-click a row to play that moment.
* **Enhance uses Upscayl.** A detection picture has Standard, High fidelity, and Fast. Standard is for everyday photos, High fidelity keeps more detail, and Fast is quicker. Each copy is kept until that window closes. Original and Enhanced switch without running Upscayl again. The camera's file is unchanged. The mouse wheel zooms the picture.

### Fixed
* **The event picture names the target in its list color.** Human is orange, Vehicle is blue, Face is purple, and Other and Animal are green. The time, the event, and YOLO26n stay white. Detection events and Recent detections both do this.
* **Detection events shows how many pictures an event kept.** A Pictures column sits between Source and the picture button. The number includes a picture asked from another camera. An event with no picture shows 0.
* **A picture rule keeps one frame when the event stays Other.** The recording opens at that event's own second and one frame is kept. An event named Human, Vehicle, or Animal, including one YOLO26n names, still opens one second before the event and keeps four frames. A camera with no recording still gets a live picture.
* **The event picture uses two lines.** The time, the target, and the event stay on the first line, beside the buttons. The camera, where the picture came from, and the count when there are several pictures stay on the next line, across the window. Detection events and Recent detections both do this.
* **A panoramic intrusion area on a recorder is drawn on the saved corners.** The area in that rule packet starts one byte later than a line. The extra zero was being drawn as part of the area, so the area ran off the corner. A longer area uses another marker and was still drawn as a wild line. That zero is left off every area. A line that starts with a zero is unchanged. The live stream is opened on the recorder. The shapes in it are the camera's.
* **The firmware line says when the camera was read.** The date at the end is the day KVision read the camera. The version is compared with the note you typed, not with a Hikvision list.
* **A G3 target box turns red when that target alarms.** The alarm names the low 15 bits of the tracking id, and the box stores those bits with a high bit set. The box turns red for that target. A G3 alarm still does not name the rule, so the box stays red for about two seconds.
* **The recorder status button goes green when a later check connects.** That check is the same as Check now. A connection that succeeds turns the red button off.
* **Close follows Ask for confirmation before closing.** With that option off, the red close button on the main window and on an extra window closes without asking.
* **A picture tool result stays until Close.** Install, Update, and Remove for Upscayl, natural language picture search, and the "Other" picture detector keep their output on the Picture tools screen. Close dismisses it. The box stays at least twenty lines tall until Close, and it grows with the output, up to the settings page. A longer result scrolls inside that box.
* **A detection does not flash an empty picture.** The live picture keeps the last frame until the next one is ready. A redraw while that next frame is copied, including a detection frame on a full-screen camera, no longer shows the empty green frame.
* **Hold to talk keeps the other person's words whole.** The speaker keeps about six tenths of a second of the voice from the camera. A late packet is not replaced with silence, so a word is not cut out. A real pause still goes quiet.
* **Hold to talk sends speech.** Speaking while the button is held is sent to the camera. The decision uses the microphone itself, before echo cancellation and before the level boost, so a normal voice is not dropped. The microphone's own noise is still not sent. Echo cancellation stays at a level that leaves the voice in place while the camera is playing.
* **Hold to talk plays the camera steadily.** The voice from the camera is kept briefly and played as the speakers ask for it, so it does not break into pieces after a few seconds.
* **Hold to talk stays audible when nobody is speaking.** Holding the button no longer sends silence. The camera can keep its microphone open, and the picture stays up until that voice actually has sound.
* **The PTZ preset list stays open while the pointer moves.** The list used to close as soon as the mouse moved. It stays open until a preset is chosen, Escape is pressed, or the pointer clicks outside it.
* **Camera settings fills the All cameras table as each camera answers.** The table used to stay empty until every camera had been read. Each row appears as soon as that camera is read, and the count above the table still advances.
* **AI search Find describes at most 200 new pictures.** Find shows pictures that already have a description, then describes up to 200 pictures the chosen days are still missing, newest first, and stops. The line under the list names what is still not in this search. When those pictures are done, Find says Find again. The regular pass is also 200. Update Index still describes the whole folder.
* **The installer installs the Python virtual environment.** A computer that has Python but not the python3-venv package can create natural language picture search. A half-made folder from a failed attempt is replaced.

### Changed
* **Upscayl and the "Other" picture detector update stop when they are already current.** Upscayl asks which program is current and leaves a model file that is already present. The detector asks whether a newer package exists and leaves an installed model in place after its checksum is checked. Reinstall downloads that tool again.
* **Natural language picture search update stops when it is already current.** Update compares the two installed commits with the ones KVision asks for. When they match, nothing is downloaded and the picture search service is not restarted. Reinstall downloads those copies again.
* **Options opens on Settings.** The gear on the main toolbar opens the Options window on the Settings tab. Presets stays in that window.
* **Edit on a recorder scrolls to the setup form.** The pencil on a LAN recorder or a LAN camera fills the form at the top of Recorders and scrolls that form into view. A saved stream still opens its own window.
* **Check all headings sort the table.** Camera Tools, Check all: click Camera, Address, or Firmware to sort the rows. Click the same heading again to reverse the order.
* **Check all lists firmware in a table.** Camera Tools, Check all opens a table of every camera: the name, the address, and the firmware version. Check, for one camera, still shows the clock and the firmware note.
* **A red recorder status is checked again quickly.** After an error, the next two checks wait 15 seconds, then 30 seconds, one minute, two minutes, and five minutes. A clean check returns to five minutes. Check now still runs at once.
* **The settings gear matches the picture.** The options button, an extra window, the manual, and the Settings row use that eight-tooth cog, with a clear hole. The toolbar gear stays orange.
* **A twelve-month image schedule is shown beside this month.** Camera settings, for one camera, draws one year beside this month's week bars when the camera has a schedule for every month. Each hour uses that scene's color. Basic is blue and Low Illumination is orange. This month's image bars use the same colors, and each scene's hours sit above that scene's bars in the same color. The heading names the month. The current month's row is teal. The speaker and the white light stay blue. A timing switch, and a schedule that is not twelve months, stay as they are. Copy as text includes the twelve months.
* **An active image schedule is shown as a week.** Camera settings, for one camera, draws an image-parameter schedule that is in use as hours and a 7 day bar, the same way it draws the speaker and the white light. A month schedule uses that month, the same hours each day. A timing switch uses the periods that are turned on, including a period that crosses midnight. A schedule that is saved but switched off stays one line. The all-cameras table is unchanged.
* **Close turns teal when a picture-tool command finishes.** While Install, Update, or Remove is still running, Close stays dim. When the command finishes, Close turns teal.
* **The picture-index line sits under Index saved pictures.** Finished, and the line that says how many pictures were already described, is directly under that button.
* **Installer downloads hide curl's progress meter.** A failed download still prints the error, including an HTTP 503 and its retry.
* **A no during setup does not print picture-tool install steps.** It says to install them later from Settings, Detection, Picture tools. A failed install still prints those steps.
* **The installer names Smart Search AI Find.** When natural language picture search is missing, the installer says Smart Search AI Find is not installed.
* **The magnifying glass zooms with the wheel.** With that tool selected on a camera tile, the wheel zooms in and out around the pointer. A left-drag still draws a box, and Shift-drag still draws the matched box. The same wheel works on a playback picture.
* **A search picture steps to the next result.** Right-click Open picture on a Smart search or AI search result opens that picture with arrows for the previous and next result. The window stays open. The Left and Right keys do the same. The highlighted result follows the picture. A play button on that window starts the recording five seconds before the picture, and the picture stays open. Closing playback puts that picture back on top.
* **The options window is called Options.** The gear tooltip says Options, and the window title is KVision - Options. Playback still calls its camera list a sidebar.
* **The settings gear has coarser teeth.** The toolbar settings button is a filled gear with broad teeth and a round hole.
* **A very small target is scored on a wider piece of the picture.** The detector is not given that tiny rectangle. The piece is more of the original picture around the box. If that piece stays Other, the whole picture is scored. A box that is already large enough still uses the camera's rectangle plus 8 pixels. A picture with no box is still the whole picture.
* **Hold to talk plays the other person while the button is held.** Their voice comes back on the talk channel and is played here. The picture goes quiet while that voice is playing, so the two do not stack. Echo cancellation keeps that sound out of the microphone.
* **Hold to talk sends at the camera's pace.** Each packet waits its own frame, about 20 ms for G.711. A quiet microphone sends nothing, so the camera can keep its own microphone open. The saved second from the button press plays out at that same pace. The tile's sound is no longer held up by the echo work.
* **Hold to talk leaves the tile audible.** Echo cancellation removes this computer's speaker from the microphone before the voice is sent. If that cannot start, the tile is silenced as before.
* **Hold to talk keeps the words said while the camera connects.** About one second of speech from the moment the button goes down is sent when the camera accepts, and the rest stays in real time. A longer wait keeps the newest second.
* **A target box is scored with the camera's red stroke removed.** The "Other" detector scores the camera's rectangle plus 8 pixels on each side when that box is large enough, after the red stroke is taken off. Human, Vehicle, or Animal from that rectangle is kept, and the whole picture is not scored again. When the rectangle stays Other, the whole picture is scored. A picture with no box is still scored as the whole picture. A box that is too small is a wider piece of the picture, and the whole picture is scored only if that piece stays Other.
* **A crop that stays "Other" is scored again on the whole picture.** The "Other" detector still scores a large enough target crop first. When that crop stays Other, the whole picture is scored. A crop that becomes Human, Vehicle, or Animal is kept.
* **Save on the PTZ pad asks for a preset name.** Type a number and press Save. The name starts as that number. Press Enter to store this view. The line under the pad says how. Escape puts the name away and does not store the view.
* **The PTZ button is only on the lens that pans.** The panoramic lens of a two-lens camera keeps the 3D button and does not show the PTZ button. The close-up lens shows both. A fixed camera shows neither. The tile asks once, the first time the pointer reaches it.
* **AI search has Update Index.** The button describes saved pictures that are not in the index yet. It does not ask a recorder. It waits while an index or a tool update is already running.
* **Recent detections leaves out a camera whose detection frame is off.** That list does not show it. Detection events still does. The window says so.
* **Recent detections enhances the zoomed view.** Standard, High fidelity, and Fast on that picture enhance the whole picture at 100%. When the picture is zoomed, they enhance only the part in the window and keep that size. Original and Enhanced switch between the two and do not run the enhancement again. Original returns to the zoom and position from the click.
* **Recent detections pictures are larger.** Each picture in that list is larger. The row is wide enough for the time, the target, the type, and the camera name.
* **AI search skips new pictures on earlier days.** Find indexes new pictures when the chosen days include today. A search of earlier days uses the descriptions already saved.
* **The detection picture says to zoom before enhancing.** Zooming to the item of interest first makes the enhancement faster.
* **The detection snapshot asks which picture to save.** Camera picture is the file the camera took. On screen is the view in the window. Enhanced picture is the last enhancement, and that choice appears after one has been made.
* **Original returns to where enhance was clicked.** Original shows the camera picture at that zoom and position. Enhanced shows the enhanced picture.
* **Original and Enhanced switch the detection picture.** After Standard, High fidelity, or Fast finishes, Original and Enhanced appear. Each shows that picture. Neither runs the enhancement again.
* **A zoomed detection picture enhances that view.** Standard, High fidelity, and Fast cut out the part in the window when the picture is zoomed, and that crop is enhanced. The result stays the size on screen. At 100% those buttons still enhance the whole picture. The camera's file is unchanged.
* **Smart search draws a line under the last camera.** The pictures start below that line.
* **Detection events shows the zone beside the type.** A row the camera named with a zone shows that number next to the type, such as Line crossing (zone 1). A row with no zone is unchanged.
* **The search calendar opens right away.** AI search marks a day from the saved picture file name and does not read the detection log. Smart search asks the recorder for the month summary. The older clip-by-clip lookup is used only when that summary is missing.
* **The new-picture line leaves when that check finishes.** It does not stay up while the described pictures are put in order. It still leaves when there are no new pictures.
* **AI search can use a start and end day.** Each says All until a day is chosen. All searches every day. A chosen day is included, and one side can stay All. Pictures outside those days are still added to the database. The highest ranking pictures in the chosen days come first. Smart search still uses its own days.
* **AI search says highest ranking pictures first.** After Find, that line still says cameras, days, and tags were not used, and that a double-click plays from that time.
* **A manual Goto link opens that section.** The heading sits at the top of the page.
* **A list follows the wheel and then stops.** Page Up and Page Down move one page of the list under the pointer. The camera-page wheel, the timeline wheel, and picture zoom are unchanged.
* **AI search drops the new-picture line when that check is done.** Find still says it is checking for new pictures while it adds them. The line goes away when the last one is added, and it goes away when there are no new pictures. The search of pictures already described continues.
* **AI search says it scans the whole event detection database.** Find still adds pictures saved since the last index. The pictures below are every described picture, best score first. Cameras, days, and tags are not used.
* **A search picture can be saved.** Right-click a picture in Smart search or AI search and choose Save picture. The copy is the same file Open picture shows, and it goes in the snapshot folder. A cropped card stays cropped.
* **A search picture opens larger.** Right-click a picture in Smart search or AI search and choose Open picture. A cropped card stays cropped in the list, and the window shows the original picture. The mouse wheel zooms, and a double-click zooms in on that spot. Double-click on the card still plays the recording.
* **The installer asks which picture model to download.** It reads the published English test, lists the models that are not beaten, and marks the recommended one. Enter downloads that model. The name is saved beside the settings and kept on a later update. At the end it says AI search needs an index, and that Index saved pictures is under Settings, Detection, Picture tools.
* **A picture card shows the weekday.** The date under the picture includes the short day, such as Wed 23 Dec 2026. The file name is unchanged.
* **AI search shows the rectangle card.** A result that matched the detection rectangle shows that crop. The saved picture file is not changed.
* **AI search shows the rectangle and the whole picture.** The words are compared to both descriptions. A picture with both shows two cards, each in its own place in the list. The rectangle card is a temporary crop. The saved picture file is not changed.
* **AI search uses ViT-B-16-SigLIP2.** Descriptions made by the previous model are left unused, and those pictures are described again.
* **AI search.** The Saved pictures button on Smart search is now **AI search**. It is disabled when Immich is not installed, and hovering it says so. Smart search itself stays available. The text box and Find sit under that button. Recorder search still shows Find at the bottom, and only after that search has pictures.
* **Saved pictures Find adds pictures the night index has not described.** It says it is checking for new pictures and adding them to the database, then searches. More than 300 new pictures is called out, with the count. Smart search stays a real-time search of the pictures it just found.
* **Search and Find start at the first picture.** When either button shows pictures, the window scrolls so the first picture is at the top. Scrolling up reaches the form again.
* **Detection logs are kept for 90 days.** Detection, frame, and other-event lines stay for 90 days. A line from exactly 90 days ago is kept.
* **An old saved picture says why it cannot play.** On Saved pictures, a picture older than 90 days with no detection line says there is a picture and no video, and no event line describes it. A picture whose line is already gone says the same. Double-click does not open playback.
* **A saved picture with no event name still plays.** A picture asked from another camera, and a still whose file name leaves off the event type, shows the camera that took it. Double-click plays that camera. Older files keep their names, so Detection events still lists them.
* **Smart search divides the recorders.** A horizontal line sits between each recorder in the camera list.
* **Smart search pages a screen.** Page Up and Page Down move a window of results. The selected picture starts that screen.
* **Smart search lists recorders first.** Pasted RTSP streams are left out. Recorders come first, then cameras that record on their own.
* **Smart search keeps its note on the bottom edge.** A missing target stays in view. A scrollbar shows when the list is taller than the window.
* **Smart search selects a result on one click.** Double-click plays it, five seconds before that moment. Page Up and Page Down move the selection.
* **Smart search scrolls as one window.** The wheel and the scrollbar move the cameras and the pictures together. The wheel moves only as far as the wheel moved, and it stops when the wheel stops.
* **Smart search calendar has Done.** Done keeps the start day and the end day and closes the calendar. Search uses those days.
* **Smart search pictures fill the window.** After a search, the camera list stays a short strip and the pictures use the rest of the height, so a row is not clipped in a half-height pane.
* **Smart search dates are a calendar.** Start and End open one window. The start month is on the left and the end month is on the right. Each month has arrows for the previous and next month. Months and weekdays are written in English. A day can be chosen when any recorder has video that day, so the recorder with the longer history sets how far back the calendar goes. The camera list fills the window until pictures come back.
* **Smart search opens from the main toolbar.** A magnifying glass to the right of Recent detections opens it. Smart on the playback bar opens the same window and fills the camera and the day playback is on. Start and end begin as today and can cover up to seven days. Each recorder's cameras can be ticked, including cameras on more than one recorder, and the ticks are remembered. Pictures are newest first. A picture shows the date when the search covers more than one day. The target crop keeps a little more of the surrounding picture. A click still plays five seconds before that moment.
* **A missing Upscayl says so on the picture.** Standard, High fidelity, and Fast stay available. Clicking one when Upscayl is not installed shows that on the picture. A missing model shows its own sentence.
* **A camera with nowhere to record says so.** Opening playback on a standalone camera that has no SD card and no remote storage shows "No SD card or remote storage." and does not search for recordings. A camera that has a card or remote storage, and a recorder channel, are unchanged.
* **The camera name on the timeline has no dark box.** The name stays at the left of the recording bar, and the bar shows through behind it.
* **Snapshot and Swap viewports leave the right-click menu.** The snapshot button on the tile still saves a picture. Dragging a tile still swaps cameras when that is allowed.
* **Today plays a time that was recorded.** From yesterday, Today keeps the same clock time when that time has already happened. When it is still ahead, playback starts just before the current time. The timeline ends at the current time, so the right side is not future time.
* **The archive time can be dragged.** The green date and time starts at the lower left of the picture. Drag it to another spot on that picture.
* **The archive picture has no name badge.** The light blue channel name and the FPS line are gone from the top left. The green time at the bottom left stays.
* **The 1 hour and 8 hour buttons play from the middle of that span.** The 24 hour button shows the calendar day and plays from its middle, or from the middle of the hours already passed when midday is still ahead.
* **Right-click Playback starts one hour before now.** The play icon on the tile starts half an hour before the current time. The saved start offset is unchanged.
* **Routine console notes stay quiet without --verbose.** The SDK IPv6 bind line, a standalone camera's recording search, and a stream read timeout print only with `--verbose`. Hardware decode and the archive picture path still print. A refused login still prints.

## [3.13.0] - 22 Dec 2026

### Added
* **Layout and grid tools has hero shapes.** The buttons are P+2, 1+5, 3P+3, 1+P+3, 1+7, 1+12, 2+8, 3+4, P+8, 2P, 2+4P, 1+2P+8 and 1+16. Each cell is 16:9. A span twice as wide as it is tall is 32:9. Cells past the new size are dropped. The layout name stays.
* **Layout and grid tools can add an empty layout.** The button adds a 1x1 layout, selects it, and the name box edits that layout. Settings edits the same name.
* **The archive shows a small live view of the selected camera.** It uses the substream and sits in a corner. The cross hides it, and Live brings it back. The recording keeps playing.
* **A maximized camera can step on a timer.** While one camera fills the layout, the top bar shows Cycle and a seconds box. It starts at 5 seconds. The shortest wait is 5. Cycle waits, then shows the next camera in that layout, the same step as the mouse wheel. A drag, a held PTZ button, or aiming pauses the remaining wait. Watch TV and an open recording hold the wait. The layout Cycle that changes whole layouts is unchanged.

### Changed
* **The archive timeline follows the button that opened it.** Right-click Playback shows the 24 hours ending now, from the same clock time yesterday to the current time. The play icon on the tile shows the half hour ending now. The saved timeline length is unchanged.
* **A covered camera shows one picture in four.** When one camera fills the wall, or the window is minimized, the cameras you cannot see keep their connection and show one picture in four. A camera on screen stays at full rate.
* **A layout tries one login before the rest of its cameras connect.** A refused password does not open the other cameras on that recorder. A timeout still lets them connect. A recorder that is already logged in does not wait.
* **The grid button is named Grid Tools.** The tip on that button says Grid Tools. An extra window uses the same tip.
* **The grid tools button is a grid.** The mark is two lines across and two lines down. An extra window uses the same mark.
* **Settings shows a book on Manual.** The row under the gear fills this page.
* **Hero layouts show the shape.** Each button draws that layout. Cyan is a 16:9 cell. Orange is a span twice as wide as it is tall.
* **Window division is one box.** Type columns x rows, such as 6x6 or 2x3, and press Enter. A smaller size drops cells past it.
* **A tile with an audio track shows a speaker.** It sits left of the yellow detection mark, in the tile's cyan. A click sets that tile's volume to 0. The name hides with a hidden cursor, and it stays off an empty tile.
* **The archive lists recorders first.** A camera that records on its own follows, by name. A pasted stream is left out. The saved recorder list is unchanged.
* **Manual moves from the main bar into Settings.** The row sits under the gear and fills this page. An extra window uses the same page.
* **Lock leaves the main bar.** An extra window still turns grid lock on and off. Tools and Settings stay disabled while it is on.
* **The empty archive button leaves the main bar.** A camera still opens its recordings from the tile or the right-click menu.
* **The 1x1 to 4x4 buttons leave the main bar.** Layout and grid tools, Settings, and an extra window still set the size of the layout that is open.
* **A group menu can turn Cycle on, and Pause is its own row.** Cycle writes the group's rotate switch. Pause holds the layout on screen. The Settings checkbox still changes the same switch.
* **Menus open at once, with short rows and no dim over the wall.** A menu has no fade and no dark overlay. The rows are shorter. The right-click menu, a group menu, and the auxiliary layout menu use the same rows. Qt still opens each menu in its own window.
* **The installer names the NVIDIA package when it is missing.** An NVIDIA card with no `nvidia-vaapi-driver` is told that hardware decode stays on the processor, and how to install the package after the proprietary driver. The installer does not install either piece. Intel and AMD are left alone.
* **Human smart search keeps more pictures.** A human search lists the newest 1000 Detection-event pictures, plus up to 300 from the recorder. Vehicle and Other stay at 400.
* **The detection frame says both rows have to match.** A frame is drawn when the kind of report and the target are both ticked. An empty kind row draws no frame. Face detection follows only its own tick.
* **Layout and grid tools names the grid.** One line in the window shows the cell grid the layout on screen is derived from, such as 18x18 or 6x6. The title bar is unchanged. Joined tiles do not change that size.
* **Layout and grid tools ends at merge.** The toolbar-layout list is no longer on that window. The window stops at Merge Highlighted Cells, and that section is the bottom of the window. Those ticks stay in Settings.
* **Each layout in a group keeps its own cycle time.** The group still has one Cycle switch. One layout can stay up for 15 seconds and the next for 7. The shortest wait is still 5 seconds.

### Fixed
* **A download keeps reading ffmpeg's error text.** The convert no longer stops because that text filled the pipe.
* **The recorder secrets lock stays quiet.** While a window is open, the background logger reads settings once a second. That read was locking the secrets file and then letting go, so the lock file appeared and vanished. A read locks it only when a password still has to be moved out of the settings.
* **Pin keeps the top bar down, and the tiles start below it.** The pin writes the saved setting. While it is on, the wall starts under the bar. An open group menu or the log menu keeps the bar from sliding away.
* **Putting a layout back, and joining or splitting tiles, finishes promptly.** Each cell was rebuilding the whole wall. The wall now rebuilds once when that work is done.
* **Replace on an older layout copy comes back.** Putting a smaller grid back told the view to remove rows that were already gone, and the window sat there. The 17 Dec copy of 14 Cams is an 18-by-17 grid.
* **A layout stays up for the seconds it is set to.** The countdown was following how fast the window drew. A lighter layout finished early. Ten seconds now stays ten seconds.
* **A YouTube channel is drawn in the tile.** Copying it from a second graphics context flashed the tile black for about a quarter of a second, about once a second. Xumo is unchanged.
* **The live wall keeps its last picture when the archive opens.** Pausing the tiles left a green frame. Each tile now keeps a copy of the picture it was showing. A tile with no picture goes black.

## [3.12.0] - 14 Dec 2026

### Added
* **The camera snapshot asks the camera, not the recorder.** The button uses that camera's own snapshot. A channel on the recorder asks the camera behind it. Quick playback still saves the frame on screen. If the camera does not answer, the picture on screen is saved instead.
* **Play Warning Message lists the camera's own warnings.** The right-click row opens that list. Choosing one plays it once. The warning saved on the camera stays as it is. A picture rule still plays the saved warning.
* **The detection sounds include Motion and Other Alarm.** Motion is the short iVMS-4200 alarm, padded so playback starts it. Other Alarm is the longer iVMS-4200 alarm. Ping stays the one a camera starts with.
* **OAN is a default news channel.** The YouTube list shows one OAN entry. It opens Amagi and Klowd. Amagi is the antenna feed and plays at 480p, the same cap as NTD. Klowd plays the 720p picture that feed publishes. A YouTube channel opened afterwards is unchanged.
* **Real America's Voice is a default news channel.** Watch TV reads the station's live feed when that channel is opened and plays the playlist the feed returns. The picture is held to the same 2 Mbit/s cap as NTD. The feed address is what is saved. The playlist is read again before it expires. A YouTube channel opened afterwards is unchanged.
* **A yellow speaker shows on a camera that played the detection sound.** It is the volume speaker, in the top right of that tile, and it stays for as long as the detection frame.
* **A camera can play a short sound when it detects something.** The sounds are Pop, Ping, Tick, Drop, Chime, Delete, Bell, Bubble, Alarm, Warning, and Whoop Whoop. Delete is a short click. Bell is two notes. Bubble rises and pops. Alarm, Warning, and Whoop Whoop are Pixabay clips used as part of KVision. Ping is the one it starts with. The detection settings choose which one, and they have a volume for it. That volume starts at the quiet level. It is KVision's own control, so it is the same on any Linux system that can play sound. The computer's main volume still applies. Each camera is switched on from its right-click menu, or from the detection frame window. The sound starts off. It plays on a report that would draw the frame, and it still plays when that frame is off. The same camera waits 10 seconds before it plays again. Two pictures of that camera share the wait. The background logger does not play it.
* **NTD is a default news channel.** Watch TV, then YouTube, lists NTD with the other news channels. It plays the English live stream at 480p. A YouTube channel opened afterwards is unchanged.

### Fixed
* **A camera stays quiet for 10 seconds after any detection.** A line, an intrusion, motion, and a face report share that wait. Both lenses of the camera share it. Another camera keeps its own wait.
* **The unused log and memory flags are gone.** `-l` and `--debug-memory` are no longer accepted. A normal start is unchanged. `--verbose` still turns on detailed logs.
* **A download that spans recording files becomes one file.** The parts are copied together into the chosen file, without reencoding the video. The separate files are removed after that file is written. If the parts cannot be copied together, they are kept.
* **Archive playback keeps the selected speed on the next file.** A new recording file starts at 1×. The selected speed, including 2×, 4×, and 6× and the same speeds in reverse, is put back when that file's header arrives.
* **Archive playback above 1× does not play sound.** 2×, 4×, and 6×, and those same speeds in reverse, drop the sound. 1× and reverse 1× still play it. The sound was being written faster than it could play, and each extra sample printed a buffer warning.
* **A missing YouTube library does not stop the install.** The mpv library is only for YouTube in Watch TV. If it does not install, KVision still installs and says that YouTube was left out. Cameras are unaffected.
* **The background logger is still there after the window closes.** Starting it no longer gives up after 8 seconds, and a logger that is still starting is not started again. Closing the window leaves that logger to keep writing detection reports.
* **A YouTube picture stays on the screen's refresh.** A 480p picture is 29.97 frames a second. The monitor is 60 Hz, and mpv shows each frame again on the next refresh. KVision was counting the frame as shown while it was still off screen, and the copy waited on the graphics chip before the cameras could finish. The frame is no longer counted until the screen has it, and the picture already drawn is shown again on each refresh. The 480p picture is unchanged.
* **Tick plays.** The clip was too short for Linux playback, so it was silent. The same tick is kept, with silence after it so it can be heard.
* **The cameras chosen for the detection sound stay chosen.** Adding the volume setting had cleared that list once. The list is read before a new setting is saved.
* **Adding a camera during archive playback keeps the time on screen.** The new picture starts at that moment. The day and the timeline stay where they were. The first camera in an empty archive window still starts near the newest recording.
* **Activate Flashing Light uses the camera's own flash time.** It reads that time before it starts. When Flashing Alarm is off, the switch is turned on for that many seconds and then put back. A five-second setting waits five seconds. A camera without the switch is unchanged. The wait does not hold the window.
* **Play Warning Message waits out the camera's own cycle.** A spoken message is 5 seconds. The siren is 3 seconds. A repeat leaves 2 seconds between plays, so two spoken plays are 12 seconds. When Audio Alarm is off, the switch is turned on for that long and then put back. The wait does not hold the window. A camera without the switch is unchanged.
* **Closing a camera while its picture is on screen no longer quits KVision.** The window was handing that picture to the screen at the same moment the decoder was released.
* **A right-click on a layout button stays on that button.** It no longer acts on the camera tile underneath.

### Changed
* **The center of the PTZ pad calls preset 1.** Type 1 and press Save to store the view. The camera's Initial Position is unchanged. Letting go of an arrow still stops that move.
* **The detection group is titled Action from another camera.** It is the same rows: a snapshot, a warning sound, or a flashing light from another camera. A line separates each row. In the camera window the audio column is Audio Message.
* **Detection frame and event source are separate columns.** The tick draws the frame and label on the tile. The choice beside it is where a camera behind a recorder is read from. A camera with its own connection says Own connection. On a recorder's bar, each label sits above its buttons, a vertical line stands between the two pairs, and the ticks and choices line up underneath. The headings, the cameras with their own connection, and the recorders share one scroll. Where there is no source choice, the column says Stand Alone Camera.
* **The archive timeline wheel stops at three days.** Scrolling out no further leaves the view where it is. Dragging moves to older or newer time and stays on the days that drag covers. A smaller wheel movement zooms by that fraction of a notch. A short or long day keeps the same moment on screen.
* **The MQTT temperature text shows an up or down arrow.** The arrow compares this reading with the previous one. A move of half a degree, in the unit on the camera, sets the arrow. A smaller move leaves it off. The first reading has no arrow. `{trend}` places it. A text without `{trend}` gets the arrow after the number.
* **An update starts the new installer when that installer changed.** The copy that was already running does not know about a new package. After the download, if `install.sh` itself changed, the update starts that new copy. That copy installs what it requires and builds.
* **The Watch TV bar has a Formats button.** It opens a small window with each picture size that channel offers, with its height and bitrate. The window is tall enough for the whole list, up to the screen. The picture that is playing is marked. Choosing a row plays that size. A new channel still starts at the size under two and a half megabits.
* **The YouTube playback bar has a Formats button.** It replaces Low, Med, and High. The button opens a small window with each picture that page offers, with its size, frame rate, codec, and bitrate. The window is tall enough for the whole list, up to the screen. The picture that is playing is marked. Choosing a row plays that picture and keeps the place in the video. A new video still starts at the medium size.
* **The YouTube tile keeps the sharpness of the mpv window.** mpv already scales the picture to the tile. The copy onto the tile, and the draw onto the screen, no longer blend neighboring pixels. The format buttons are unchanged.
* **Add camera and Replace camera list the house cameras first.** They are A–Z by the name on the row. A recorder's channels are A–Z by that name, and a number in the name counts as a number, so 2 comes before 10. A pasted stream comes after the cameras. Playback keeps its own order.
* **Toggle Full Screen uses the main window's full-screen button.** The wall covers the monitor. The layout tools window stays in front of that wall, so it can be closed or used again. Escape leaves full screen.
* **The toolbar grid buttons stop at 4x4.** The temporary-grid buttons on the main window and on an extra window are 1x1 through 4x4. A saved layout that is already larger stays as it is. 5x5, 6x6, and the larger sizes are still in Layout and grid tools.

## [3.11.0] - 6 Dec 2026

### Added
* **One camera's event can ask other cameras for a picture, a warning sound, or a flashing light.** Settings, Detection, "Picture from another camera." Each row names the camera that detects and the events that count. Smart motion names a person, vehicle, or animal. Plain motion does not. Plain motion asks the other camera even when it is not written to the detection log, and it does not add a Detection events line. The event list stays open while several events are ticked. Choose cameras opens one window: Snapshot, Audio alarm, and Flashing alarm are separate ticks on each camera. A picture opens from the detecting camera's line in Detection events, and the caption names the camera that took it. One picture per visit. No rows means nothing is asked. The background logger uses the same rows while KVision is closed.
* **A YouTube video can be paused and skipped.** The bar on the picture has play and pause, a ten-second back and forward, and a line you can click to move through the video. A live channel has play and pause. The size buttons are Low, Med, and High, and it starts at Med.
* **A YouTube videos tab lists that channel's videos.** A saved link such as a channel's /videos page opens those videos on the tile, twenty-five at a time. Load More fetches the next twenty-five. Picking a video plays it. A live link still plays as soon as you pick it.
* **The installer supplies yt-dlp for YouTube.** `./install.sh` downloads the official program when KVision does not already have a copy. `./install.sh --update` updates that copy. `./install.sh --no-youtube` skips it. A download that fails still finishes the install. A yt-dlp in ~/.local/bin is left in place and is used first. The copy from the installer is used before an older package such as Ubuntu's.
* **A YouTube video plays in the tile with mpv.** Low, Med, and High ask for a picture near 360p, 480p, and 720p, and it starts at Med. mpv joins the picture and the sound. The controls stay on the picture. Cameras are unchanged. A red "Starting the channel" sign meant the player never opened, because the desktop number format blocked it. That is fixed. The picture is upright. Short black lines still cross that picture. Low, Med, and High choose a picture and a sound from yt-dlp's format list, then mpv is given those format numbers, such as format=397+249. The tile decodes with VAAPI and gives mpv the X11 display that decoder uses. The picture stays in the tile. A live channel whose sound has no codec name is still paired with the picture.
* **Watch TV can play a YouTube channel.** Watch TV, then YouTube, lists the channels ticked in Settings under Watch TV. The list starts with NBC News NOW, ABC News Live, CBS News 24/7, Sky News, Al Jazeera English, DW News, and France 24 English. A tick shows that channel on the tile. A built-in channel stays in the list. The tile gives the page to mpv and does not save the channel on the layout. Without yt-dlp, YouTube stays out of the menu.
* **Public lists.** Settings has a Public lists tab. A JSON list of public cameras, such as the Maryland highway list, fills a 2 by 2 layout named Public list. Previous, Next, and a page list move through the list four cameras at a time. The page count is the number of cameras divided by four, rounded up. Those cameras are not added to Recorders. The California streaming-video page is read from the website: each camera page is opened, its stream address is kept, and the result is saved as a JSON list.
* **Texas highways.** The Public lists add button can save the Texas highway camera list. A still picture is left out. Texas video needs a short ticket from the highway department, read when a page is shown. A picture stops when that ticket expires. Showing the page again starts it.
* **Watch TV on one tile.** Right-click a tile and choose Watch TV. That tile lists the usual free-TV groups, such as News, Sports, and Movies. A channel plays on that tile only. The other tiles stay on their cameras. Camera puts the tile back. The channel address is read when the channel is chosen and is not saved with the layout.
* **Watch TV has a live guide.** Live, at the top of the groups, fills the layout with every channel and what is on now and next. Picking a channel plays it and returns the tile to the size it was. Back does the same without playing.

### Changed
* **Watch TV tries list 10032 when list 10006 cannot be read.** The usual list stays 10006. A failed read, or an answer with no live channels, asks for 10032 before the saved copy. The what's-on row follows the list that answered.
* **Watch TV asks for one lighter picture.** A channel offers several picture sizes, and the tile was downloading every size at once. It now uses one size of about two megabits.
* **Watch TV stays out of the menu without an internet connection.** The row is shown when a public reachability check answers. Cameras on the local network keep their own menu. A tile that is already showing a channel still offers Close TV.
* **Watch TV has its own volume.** A muted camera stays muted. The channel starts at half volume, with the volume bar on the channel bar in front of the picture. That bar hides after about five seconds. Moving the pointer over the picture brings it back.
* **Watch TV lists continue on the next page.** A category list or a channel list that is taller than the tile keeps every row. Previous and Next move one screen at a time. The wheel does the same.
* **Watch TV uses its own FFmpeg options.** Opening Watch TV sets that tile's camera options aside. The channel is probed for five seconds, up to 5 MB, so its sound header can be read. Closing the channel puts the camera options back. A save while the channel is open still stores the camera options.
* **A public list that has been read stays on this computer.** Read list and Show on the wall open that copy. Update from the website is the only button that reads the site again.
* **Hovering a public-list page shows the cameras on it.** The page list names each camera on that page when the list has a name for it. A camera with no name is left out.
* **Choosing another public list clears the region filter.** A region from the previous list was still applied, so the new list matched no cameras. The region menu could show All while that old region stayed in effect.
* **A picture the graphics chip stores in a wider row stays on the processor.** Copying that row into a window of the picture width drew horizontal lines. A row that already matches the picture stays on the graphics chip.
* **Open Hikvision page looks up a panoramic camera by its DS model.** A camera that reports DT387G2P was sent to a search for dt387g2, and Hikvision's site finds nothing unless the name starts with DS. That camera is now looked up as ds-2cd3t87g2p.
* **Backup all cameras lists one camera per line.** When the batch finishes, the backup panel lists every camera on its own line: its name, its address, then whether it was successful. A camera that did not save is shown in red, with a short reason in place of that note.

### Fixed
* **Open camera web UI leaves the browser on its own.** Closing KVision no longer waits for that browser, and the browser's messages stay out of KVision's terminal.
* **The YouTube tile has a picture on Wayland.** The sound played and the picture stayed black or choppy. X11 still decodes with VAAPI on its own picture thread. Wayland draws the frame into the tile on the window thread and does not wait there, so the cameras are not held. It does not open a Wayland display, because that crashes the decoder, and it decodes with vaapi-copy. A few empty draws are read, then the first draw that holds a picture is read back once, one pixel, because this window samples that tile as black until a finished draw is read. Later frames are not read. The picture's color settings are left alone.
* **The YouTube tile is a solid picture.** The wall was blending the finished frame onto the tile, and Qt draws that tile as if it were translucent. The copy now replaces the tile, the way mpv replaces its own window.
* **The YouTube tile keeps its frames while the cameras draw.** mpv waits on its own thread and scales the picture to the tile, the same way its own window does. The wall copies that finished picture and does not scale it again.
* **Camera decoder notes stay quiet without --verbose.** Opening YouTube replaced FFmpeg's logger, and closing it put FFmpeg's own logger back. HEVC errors, the CUDA line, and short RTSP probes then printed on a normal run. KVision's logger is put back when that player starts and when it closes.
* **The first Tracking still is taken while the PTZ is still parked.** The still was asked for when the lens reported that it had left its park preset, so a target crossing the parked view was often already gone. That first still is now asked for when the wide lens names the target. The Tracking line is unchanged, and the later stills stay one second apart. A snapshot KVision asks the camera for is sent before a picture the recorder is only storing, and that stored picture is fetched afterward.
* **MQTT overlay text uses the saved camera login.** The overlay list is stored without the camera password, and the update was reading that list, so every camera said the address or login was missing. The saved password is put back before the update. An entry that has no overlay password uses the login saved for that camera. A camera that belongs to a recorder uses that recorder's login once the recorder's camera list is known.
* **Check now tries a rejected recorder login once more.** A rejected password stayed refused until KVision was opened again, so Check now repeated the same failure. Check now tries that login once. The five-minute check still does not.
* **A YouTube channel is left alone until its picture arrives.** The tile counted the player's first redraw as a picture, then opened the channel again while the real picture was still on the way. The tile stayed on "Starting the channel...". A frame now counts only after the picture size is known, and that first wait is long enough for a live channel.
* **Qt stays on OpenSSL 3 when the camera libraries are already loaded.** On some starts Qt searched the camera library folder, bound OpenSSL 1.1, and then refused every secure connection. The channel guide was one of those. The launch script points the plain libssl.so and libcrypto.so names at the system OpenSSL 3 before that search. The camera libraries still open their own OpenSSL 1.1 by name.
* **YouTube uses the installer's yt-dlp when the system copy is too old.** Ubuntu's yt-dlp can report that a live channel has no formats. The tile then turns red while it still says it is starting. A yt-dlp in ~/.local/bin is still used first. Otherwise KVision uses the copy the installer downloaded.
* **Watch TV can read the channel guide while the cameras are open.** The camera libraries load an older OpenSSL. Qt could then refuse secure connections for the rest of that run, and the tile said the channel guide could not be read. Qt opens its OpenSSL before the camera SDK starts. A start can still bind the older library when Qt searches the SDK folder first. The launch script above stops that search.
* **The install build finishes when the player tests are linked.** The picture player called a graphics-row notice whose body lived in another file. The test program now gets that notice from the same header.
* **An update installs a package the new version needs.** The running installer kept its old package list after the download, so a computer without libmpv-dev stopped during the build. The update now starts the new installer before it installs packages.
* **YouTube list controls sit on their own row.** Previous page and Load More fetch another 25 videos. Previous and Next move through the videos already loaded when the tile cannot show them all. Hide stays at the right.
* **The YouTube list can be closed while a video is playing.** Hide puts the list away and leaves the video that is already playing. The picture stays if you had opened another channel in that list.
* **A YouTube channel shows its picture.** The address yt-dlp returns is opened on the tile the same way a Xumo channel is. While that address is being fetched, the tile says it is starting.
* **Leaving a Watch TV channel can interrupt a wait.** A channel whose sound timestamp runs long no longer holds the window when you leave it.
* **Choosing a channel from the live guide no longer locks the window.** The tile waits until the click is finished before it shrinks back to its place in the grid.
* **The wheel does nothing on a Watch TV tile.** Scrolling that tile no longer changes the layout, zooms the picture, or turns the guide. Previous and Next still turn the guide page. A selected Watch TV tile keeps the wheel off the rest of the layout too.
* **Choosing another public list starts on page 1.** The page number belonged to the previous list, so California could show page 75 of 4. A page past the end of the list that was just read also returns to page 1.
* **Public lists opens ready for another list.** The name and address boxes are empty when a list such as Maryland highways is already saved. That list stays in the menu. The add button names the next built-in list that is not saved yet.
* **Maryland, California, and Texas highways start in Public lists.** A new install already has those three lists. An install that is missing one of them receives it once. Removing a list after that leaves it removed.
* **A refused public stream no longer locks the window.** Nine cameras starting together, and a web address that answered 403 being opened again every second, held the display. The wall shows four cameras, one after another. A refused web address stays stopped.

### Removed
* **Public lists.** Settings no longer reads a catalog of highway cameras or pages them onto a layout. Add one RTSP, HTTP, or HTTPS stream and put it on a layout. A layout already named Public list is left as it is, with the streams that were on it.
* **Unstick event detection.** Camera Tools no longer has the control that switched a camera's Surveillance Center notification off and back on.

## [3.10.0] - 28 Nov 2026

### Added
* **Video stream for every camera.** Settings > Camera Tools has **Choose streams...**. Auto, Main, Sub and Third, one mark per camera. A choice takes effect at once on every layout that shows that camera, and a camera added to a layout later keeps it. Auto uses the sub-stream on a multi-camera layout and the main stream when that tile is alone. Each of those layouts is listed under the camera with an **Exclude** tick: a ticked layout keeps the stream its tiles already have. Right-clicking a stream on a tile sets that tile and ticks Exclude for that layout. Clearing the tick puts the layout back on the camera's choice.
* **Target boxes and VCA lines for every camera.** Settings > Camera Tools has **Choose cameras...**. Standalone cameras are listed first. A dual-lens camera is that camera and its two lenses, and a recorder is listed after them with one row per channel. Target Boxes and VCA Lines are two separated columns, and each tick lines up under its heading. A tick takes effect at once. The same ticks as the right-click menu. The camera is not changed.

### Fixed
* **Overlay text from MQTT keeps its saved list.** Opening that window was saving an empty list over the cameras already stored. A following start fills that empty list from the newest settings backup that still has entries. Clearing the list in the window stays cleared.
* **Target boxes recover after the report clock runs ahead of the camera.** A later target report is drawn again, without reopening the connection. Rule lines were already unaffected. Changing layout no longer crashes while those connections are closing.

### Changed
* **Updating from a release tag returns to master.** `./install.sh --update` switches a folder that is sitting on a release tag back to `master`, then pulls and rebuilds. A folder already on a branch stays on that branch. Releases 3.0.0 through 3.9.0 do not contain this script, so those installs run `git checkout master` first.
* **Opening playback from one camera fits that picture.** Right-click Playback, and the tile's playback button, size the archive window to that camera and keep the timeline buttons on the screen. Opening playback for a whole recorder still uses most of the screen.
* **Tile controls use orange-red.** Volume, zoom, PTZ and the talk button light up in orange-red, and the zoom box is the same color.
* **Region entrance is green and intrusion is orange.** They no longer match the blue recording bar or the red line-crossing marks.
* **Layout & Grid Tools explains its sections.** Window Division says to hold a square (or press F2) to type a custom size such as 2x3. Geometry Ratio, Grid Operations and Toolbar layouts have a short tip too.
* **The auxiliary window toolbar is larger.** Its buttons and icons are one and a half times the main window's, so they stay easy to use at normal size on a 1080p screen.
* **Auxiliary window size.** Settings > User Interface Settings chooses the scale of the next auxiliary window: same as the main window, Normal (1), Medium (1.5), or Large (2). Normal is the default, so a 1080p screen is not drawn at the 4K scale.
* **Camera lists shade every other row.** Detection frame and event source, Video stream, and Target boxes and VCA lines use alternating row colors, so a tick lines up with its camera. A recorder name stays on its own bar.
* **Detection frame and event source lists cameras in order.** Standalone cameras come first, then dual-lens cameras, each alphabetical. Recorders follow, alphabetical, with channels in channel order. The **All on** and **All off** above the list switch those standalone and dual-lens cameras. A recorder's own buttons switch that recorder. Saved HTTP and RTSP addresses are left out.
* **Detection events opens with 10 entries.** **Load 25 more** still adds the next 25 older entries. The window opens at once and then reads the log. While that read runs it says **Loading events**.
* **The tile right-click menu keeps every row in place.** Rows that do not apply to the tile are gray, including a camera action that is still being read. The menu no longer fades in.

### Removed
* **The camera burn-in for rule lines.** Camera Tools no longer asks a camera to draw its rule lines into the sub-stream. KVision draws the lines on the tile. A panoramic camera has no such switch.

## [3.9.0] - 22 Nov 2026

### Changed
* **Detection events loads 25 entries at a time.** The window opens with the newest 25 matching entries, and **Load 25 more** adds the next 25 older entries.
* **Camera settings names the targets of each detection rule.** On the Detection lines, motion, intrusion, line crossing, region entrance and region exit now add the targets that rule is set for (human, vehicle, animal, other). Each region or line slot is counted when it is switched on or when a shape is drawn for it, because some cameras report every slot as off even though the rule is on. When the rule is on but no slot is enabled, the first slot's targets are shown.

### Added
* **Add Stream.** Settings > Recorders has an **Add Stream** button. A name, an `rtsp://`, `http://` or `https://` address and an optional description are saved with the other recorders as a one-channel camera. This includes HTTP Live Streaming (HLS) `.m3u8` playlists, which play through the existing FFmpeg player. The entry appears in Add camera and Replace camera, and the address is kept across a restart and an import or export. A password with `@`, `#` or `%` is encoded. The address is not written to the log. Edit and delete use the same card as a recorder. An address that does not answer is not contacted at startup, so it cannot stop KVision from opening. PTZ, detection, playback and smart search stay on Hikvision cameras.
* **Live target boxes.** Right-click a Hikvision tile > **VCA** > **Target Boxes**. KVision draws a box on every person or vehicle that camera is tracking, green, and red while that target sets off a rule. The boxes are read from the camera's own smart data over a light connection, so they show on the main stream and the sub-stream, and the camera is not changed. A box glides from one report to the next. The tick is remembered per camera. Boxes are not drawn while the tile is zoomed or at 1:1, or while the archive window has paused the live pictures. Playback can draw the rule lines and target boxes stored in the recording; the control on the playback picture hides or shows them, and they are shown until you hide them.
* **VCA line rules are drawn on the tile.** Right-click a Hikvision tile > **VCA** > **Show VCA Line Rules** draws that camera's lines and zones on the picture, in blue, and red while that rule is in alarm. They come from the same smart data as the target boxes, so they show on the main stream and the sub-stream, and the camera is not changed. A panoramic camera that has no switch for burning the lines into its video (a DT387G2P) shows them this way. On one panoramic camera the rules after the first one start with a zero byte, so they were being left out; every rule in that list is drawn. Turning the lines on while target boxes are off paints them straight away. Before, the tile only redrew when a target report arrived, so the lines stayed hidden until the stream was switched. The tick is remembered per camera. The lines are not drawn while the tile is zoomed or at 1:1. Camera Tools still has the separate switch that asks a camera to burn the lines into its own sub-stream, for cameras that have that switch.

### Documentation
* **The event-picture outline is a camera choice.** The manual now says to leave **Overlay Rule Frame and Target Frame on Background Picture** off when pictures are viewed in KVision, so KVision can draw the box and the zone and the tick can hide them. Turn it on only when those pictures are also opened outside KVision. The live-stream switches next to it are a separate choice.

### Fixed
* **Startup from a folder that is gone.** Launching from a directory that no longer exists made fontconfig refuse its config and report "out of memory", and the shell printed `getcwd() failed`. KVision now moves to the home directory when the launch folder is gone, so fonts load. The shell can still print its own one-line notice, because it does that before KVision starts.
* **A device with no detection stream is noted once.** A doorbell, or any device that answers 404, 405 or 501 on the event stream, was warned about on every start. The note is kept, and later starts stay quiet. KVision still asks again every 30 minutes, and uses the stream if the device starts offering it.
* **VCA lines on a G3 camera.** A G3 sends its rule list in a layout the line drawing skipped, so Show VCA Line Rules drew nothing on those cameras. The lines and zones are read from that layout now. A packet sometimes leaves a rule out, and that rule stays on screen until a later packet sends it again.
* **Closing Camera settings stops an All cameras read.** The read walks every camera one after another. Closing the window now stops it, including the request already in flight, instead of leaving it running through the rest of the list.
* **Camera settings reads both lenses of a two-lens camera.** A camera that sits on two recorder channels (the close-up and the wide lens) was read as one, and only the first lens was asked. Video, picture and detection are now read once per lens, and each section is named with that lens. In the All cameras table the Motion, Intrusion and Line crossing cells name each lens. Device, time, network, storage and users stay one section.

## [3.8.0] - 19 Nov 2026

### Added
* **Smart search in playback.** The playback bar has a **Smart** button. Click a recorder in the list on the left to search every camera on it, or click one camera to search only that camera. Neither has to be on screen. Nothing is ticked until you tick it. Target Type is Human, Vehicle, Face and Other. Event Type is Line crossing, Intrusion and Region entrance. Human, Vehicle and Other come from that day's Detection-event pictures, cropped to the target. Human lists the newest 200, plus up to 100 from the recorder. Vehicle and Other list the newest 400. Face comes from the recorder's face search. An event tick keeps only that event. The line at the top names the camera when one is selected. The text under each picture shows the camera, the target, the event and the time. Clicking a result starts five seconds before that moment. A camera that only keeps event recordings on its card lists those recordings instead, and the note says KVision's Detection events may have the properly tagged event for the video timestamp.
* **Camera settings shows H.265+ and H.264+.** On the Video lines of the Camera settings window, a stream whose camera has its smart codec setting on now reads `H.265+` (or `H.264+`). It is the camera's current setting, read from the stream settings; the video stream itself does not show it. The channel status badge on the tile is not changed and still reads plain `H.265`, because the badge shows what the decoder receives and a setting changed a moment ago could make it wrong. Cameras that do not report the field read as before.
* **Max bitrate tool for the video streams.** Settings > Camera Tools has a new **Max bitrate of the video streams** box: pick a camera (or use the all-cameras buttons), pick **Sub-stream** or **Main stream**, type a number in kbps. **Read** and **Read all** only look (Read all opens a window with one card per camera). **Set on this camera** and **Set on all cameras** write it, after asking first. It sets the camera's own Video > Max. Bitrate on every stream of that kind (a two-lens camera has one per lens and both are set). A stream has its own limit (8192 or 16384 kbps on the cameras checked), read from the camera, and a value outside it is skipped and reported, never forced. The whole stream setting is read first and written back with only the bitrate numbers changed, then read again: the card says whether the camera now reads the new value and whether anything else in the stream changed. The number is written to both the cap of a variable-rate stream and the rate of a constant-rate one (every camera checked keeps them equal). Every change is noted in `logs/BitrateChanges.log` with the old and new value. A camera without that kind of stream is reported and left alone, and a refused login is not tried again. Tested on a PTZ camera with a round trip (512 to 768 and back, and a 20000 that was refused as out of range); it ends as it began.
* **The video encoding on the channel status badge.** With "Show channel status in the top left corner of the viewport" ticked, the badge now reads for example `MAIN | RTSP | H.265 | 30 FPS | 4.2 Mbps`. It is the encoding of the stream the tile is playing (H.265, H.264, MJPEG, MPEG-4, MPEG-2, or the codec's own name for others), read from the stream itself, so it changes if the tile switches between a main stream and a sub-stream that use different encodings. It shows once the video is up, and is left out for a tile on the Hikvision SDK player and for a quick playback, which do not report it. Checked against real cameras: a PTZ camera's main stream reads H.265 and its sub-stream H.264, a doorbell's main stream H.264.
* **Rule lines: a note that they are on the sub-stream only.** The Camera Tools box, the right-click tooltip and the manual now say the camera draws its rule lines on the sub-stream and not on the main stream. Checked on a G3 with the switch on: a picture of the sub-stream had the blue rule lines and a picture of the main stream, taken a second apart, had none. Whether target boxes follow the same rule was not seen (nothing was in view).
* **Camera status: how a camera itself is doing, in Camera settings.** The Camera settings window (Settings > Camera Tools > Camera settings) has a new **Status** section after Device, and the right-click menu has **Quick tools > Camera settings**, which opens that same window already on the camera you clicked and reads it at once (a window already open for that camera is brought forward and read again), so the status is one section among the camera's other settings. It replaces a small separate status window. It reads the camera's own status page and shows how long it has been up (a restart in the last hour is orange, in the last day a note), how busy the processor and memory are (orange for a processor at 95% or more and for memory at 97% or more or under 12 MB free, since most cameras sit at 80 to 95%), how often it has restarted and how long it has run in total, the work done by its moving parts (zoom, focus, iris, pan and tilt, and the day/night filter), the time it has run in each temperature range, and whether the fan or heater is on. Values are drawn green, grey, orange or red by state; a copy to text marks a warning with the word [WARNING] so it survives without the color. Most fixed cameras do not keep a restart count or running time and read 0; the row says so. The running time is counted in minutes (measured: the camera does not say). The processor figure jumps from second to second. The status page is read right after the camera's device information, before the other reads, so the figures show the camera at rest and not after the burst of reads that follows (measured on a G3: a burst of 18 reads added about 5 points of processor load and used about 0.8 MB of free memory). The all-cameras table gains **Up**, **CPU** and **Memory** columns with the same colors (the restart count is left out of the table: most fixed cameras do not keep one). It only reads: nothing on a camera is changed, and a refused login is not tried again. A doorbell has no status page. This replaces the separate Camera status box that was briefly in Camera Tools.
* **3D badge: draw a box on the wide lens and the PTZ lens turns and zooms to it.** On the wide-lens tile of a two-lens PTZ camera (the fixed panoramic view) a small **3D** badge shows with the other badges at the bottom right. Press it, then drag a box on the picture. KVision sends the box to the camera's own 3D positioning call (`PUT /ISAPI/PTZCtrl/channels/<wide lens>/position3D`), the camera turns the close-up lens to that spot and zooms in by how small the box is, and the mode stays on, so you can draw box after box, until you press **3D** again. It also ends when the tile is zoomed in or put at 1:1. The badge shows on any PTZ lens that lists 3D positioning: the wide lens of a two-lens PTZ (a box picks a spot in the whole scene and the close-up lens turns to it) and also the close-up lens and a single-lens PTZ (a box re-centers and zooms that lens on what it already shows; tested on a two-lens PTZ). Fixed cameras do not get it. The camera is asked once, the first time the pointer is over the tile. The badge is dimmed while the tile is zoomed in or at 1:1, because the box would not match the picture. While it is on the badge is lit and a note at the top of the tile says so. It does not need the PTZ pad open. Nothing is stored on the camera, and a refused login is not tried again. Checked on a two-lens PTZ: a box drawn on an object in the wide view framed that object on the close-up lens. The PTZ pad has the same **3D** button in the empty slot between Zoom out and Zoom in, so you can aim without moving the pointer to the corner; it shows only on a lens that offers it, lights up while the mode is on, and does not send a PTZ command.
* **Scan network when adding a recorder or camera.** Settings > Recorders has a **Scan network** button. It sends the Hikvision discovery request (SADP, multicast UDP 37020) on every active network of this computer, so a computer on two networks finds devices on both, and lists each device once with its model, address, serial number and the network that heard it. Click a row to fill in the address and ports; you still type the login. Devices already added are greyed out, a device that is not activated is flagged, and so is one on a different subnet from this computer. It sends no password. A camera that sits behind a recorder you have already added is left out of the list, because it is reached through that recorder. On each small network (a /24 or smaller) the same inquiry is also sent to each address, because the DS-7732 recorder answers that and does not answer the multicast. Adding by address still works if a device has discovery turned off.
* **Detection log: leave things out.** The "Hide unlabelled motion" box is replaced by two menus at the bottom of the window, **Targets** and **Types**. Tick what to leave out (the top menus pick what to show). Targets also has "Unnamed motion", which is what the old box hid.
* **Reboot a camera.** Right-click a tile > Quick tools > **Reboot Camera**, or Settings > Camera Tools > **Reboot a camera** for a camera that is not on a tile. You are asked first, because the camera is offline for a minute or two and records nothing meanwhile. Only that camera is restarted, with its own address and saved login, one try (a refused login is not tried again). A recorder is never restarted: the camera is asked what it is first, and an NVR or DVR is refused.
* **Face detection reports are used.** A camera with face detection on (a DS-2CD2483G2-I did) sends "facedetection" while a face is in view. KVision used to put it in the "unrecognised events" log. Now the first report of a run is written to the detection log as "Face detected, Face detection", the tile shows a purple "FACE DETECTED" label for the usual hold time, and the Detection Log window can filter on "Face detection". The report names no box, so there is no frame around the face. The label has its own **Face detection** checkbox next to the kinds of report that may show a frame (it was tied to "Other smart events" before). A setting saved earlier gets it ticked once if "Other smart events" was ticked, so nothing changes until you untick it. The log line is not affected by the checkbox, only the tile label. No picture is taken for a face report: the camera sends none with it. The two settings headings now read "Show a tile frame highlight and label for these kinds of report" and "...for these targets", which says what they control: the colored border and label on the tile. Each has a small "?" with a hover note saying these tick boxes only decide what is drawn on a tile, not what the camera detects or what is logged and pictured.
* **Quick tools has three new camera controls.** Each shows only on a camera that reports the feature, and each changes only the camera you right-clicked.
  * **Noise filter (camera sound):** the camera's own "Environmental Noise Filtering" switch (web page: Video/Audio > Audio). It shows a tick when on. The camera is read when the menu opens, the switch is set the other way, and the notice says what the camera now reports. It is an on/off switch; the 0 to 5 levels in Hik-Connect are a filter in the phone app and are not on the camera.
  * **Activate Flashing Light:** makes the camera's built-in light flash, and the camera stops it by itself after its own programmed time. Some newer cameras (a G3 was tried) accept the command but have no on-demand strobe, so nothing flashes there; the tooltip says so.
  * **Play Warning Message:** plays the sound, volume and number of times already set on the camera (web page: Event > Audio Alarm). It uses the web page's own Test call first, which works on a G3 where the Hik-Connect call does not, and the app's call as a fallback. It is loud.
* **Settings > Camera Tools: new "Camera clock and firmware" box.** Check shows one camera in the box; Check all opens a window with one card per camera, filled in as each camera answers, with a count of how many are fine and how many need a look. They read each camera's own clock and compares it with this computer's, and shows its firmware version, build date and model. A clock more than two minutes off is flagged in orange, with the time source (NTP server or set by hand). After a Check you can type the newest firmware version you see on Hikvision's page for that camera's model and press Save; a camera with an older version is then marked "update may be available" (the cameras cannot check for updates, and Hikvision's site cannot be read by a program, so this is a note you keep, one per model). The results are drawn with the same cards as the detection setup check (tick, orange or red, a click opens the lines, "Open camera web page", "Check this camera again"), in the single check and in the Check all window. "None noted for this model yet" is red, so a camera with no firmware reference stands out even when its clock is fine. A firmware that matches is no longer called "fine": the card says "Clock fine, firmware matches your note of 14 Nov 2026" and the line says it is your own note typed in by hand on that day, not a check with Hikvision, with the day of the check. Pressing Save records the day; "Confirm today" (the same version again) renews it after you look at Hikvision's page again, and an empty field with "Remove note" removes the note. Cards show the date as well as the time. "Open Hikvision page" opens Hikvision's product search for the start of the model name with its generation (for example ds-2cd2347g2) in your browser. It only reads: nothing on a camera is changed, and a refused login is not tried again.

### Changed
* **Smart search names one camera when one is selected.** The line at the top of the window says every camera on the recorder only when the recorder row is selected. A camera row says that camera's name.
* **Smart search starts with nothing ticked.** Target Type is Human, Vehicle, Face and Other. Event Type is Line crossing, Intrusion and Region entrance. Tick the ones you want. An event tick keeps only that event. Human lists the newest 200 Detection-event pictures, and up to 100 more from the recorder. Other lists the newest 400 Detection-event pictures logged as Other.
* **The Detection events row follows the picture.** Click a picture and that row is highlighted. The next and previous picture move the highlight to the row of the picture on screen, and scroll the list only when that row is out of view.
* **Opening a recording at an event time brings the timeline with it.** The red marker is centered on that moment, and the event marks for that camera and day are loaded with the recordings. A camera added from the list was asking for recordings only, so its timeline had no event marks.
* **Archive playback starts quiet.** A recording starts at one tenth of full volume instead of full volume. The slider and the loud button still turn it up.
* **Presets can be moved up and down.** Settings > Presets has one round up button and one round down button on the left of the list. Click a layout to select it, then move that row. The layout buttons on the top bar follow the list order. Moving a row past the layout on screen still switches that picture.
* **Presets is one list of layouts.** The separate ONVIF/RTSP, NVR view, and NVR preset sections are gone, because a tile can hold a camera from any recorder. Adding a recorder still makes one starting grid named after it. Editing a recorder updates tiles that still point at that recorder and leaves the rest of the layout alone. Removing a recorder no longer removes layouts.
* **The toolbar grid buttons stop at 6x6.** The temporary-grid buttons on the main window and on an extra window are 1x1 through 6x6. A saved layout that is already larger stays as it is. Larger sizes are still in Layout and grid tools.
* **While a camera is maximized, the mouse wheel moves to the next camera in that layout.** Scrolling up goes to the next camera and scrolling down to the previous, wrapping around and skipping empty cells. The layout stays the one the camera came from. Ctrl+wheel still zooms. On the grid, the wheel still changes layouts.
* **A panoramic that is only a little wider than its tile fills the tile.** The empty strips above and below are closed by stretching the picture taller, by no more than about a third. A picture much wider than the tile keeps the bars. A 4:3 picture in a 16:9 tile still fills the tile sideways, as before.
* **The Event picture "Target and zone" checkbox is shown only when KVision draws on that picture.** A picture whose camera already drew the frame has nothing added, and the checkbox is hidden there. Unticking it still hides the box and zone on a picture KVision does draw.
* **Live pictures pause while the archive is open.** Settings > Playback has **Pause live view while archive playback is open**, on by default. Opening the archive drops the live streams on this window and leaves the last picture on each tile; closing it connects them again. A second window keeps its own pictures, and the background detection logger keeps running. Turn the option off to leave the live grid running behind the archive.
* **The archive timeline no longer stays on "Loading recording availability info...".** The quick 24-hour search and the day searches share one answer. The first answer used to be treated as the quick search and a later day was left marked as still loading, so the banner and its spinner never cleared. The quick search is now recognised by the start time it asked for.
* **The global FFmpeg socket timeout is applied on FFmpeg 5 and later.** The saved option is still `stimeout` (5 seconds). FFmpeg 4 uses that name. FFmpeg 5 and later call the same limit `timeout`, and the player now passes the saved value under the name of the FFmpeg it was built with. On FFmpeg 4 a key named `timeout` is still left out, because there it means "wait for an incoming connection". `fflags` is saved as `+nobuffer`, which adds the no-buffer flag without clearing FFmpeg's other default flags.
* **The Targets and Types filters in the Detection window stay open while you tick, and the ones that pick what to show take several ticks.** The leave-out lists were menus that closed after every tick, and the show lists were drop-downs that picked one thing. Both are now the same small list of tick boxes with a Clear button, so you can show, for example, Human and Vehicle together; none ticked shows everything. The log is reloaded once, when you close a list, not after every tick (reloading a long log for each tick was slow). They are now a small list of tick boxes with a Clear button, closed by Escape, by pressing the button again, or by a click outside (the click outside was seen to close it only at some spots in a test; Escape and the button always work).
* **A camera with no event stream is left alone for a while.** When a device answers 404, 405 or 501 to the event stream, KVision now remembers it for a quiet period and tries once more after that, instead of asking again each time a tile stops or the logger rebuilds its plan, and the warning is shown once per session.
* **Force Fit removed from the tile's right-click menu**, with its `forceFitCameras` setting. (It was listed under earlier versions of this file.)
* **`./install.sh --update` restarts the background detection logger** when it is running, so it does not keep running the old build after an update. Nothing happens when the logger is not installed or not running. KVision itself still has to be closed and reopened.

### Documentation
* **User manual brought up to date** (the Instructions button). Three new sections: the right-click menu and Quick tools, detection events (tile labels, settings, the log window and its files), and Camera Tools. Fixed what no longer matched the program: the options window's tabs (Viewport Details and Layout tools are a dialog and a window, not tabs; Import / Export was missing), the language choice (English only), the default snapshot and video folders (`~/Pictures/CCTV`, `~/Videos/CCTV`), and leftover Polish button names. Removed the note that the manual is machine translated.

## [3.7.0] - 14 Nov 2026

### Added
* **Right-click on a camera: new "Quick tools" sub-menu.** Force Fit, Reload, Check detection setup and Change settings moved into it, so the main menu is shorter. It also has a new entry, **Rule lines on/off (VCA lines)**, that reads that one camera's own switch for drawing its rule lines and boxes on the video stream and sets it the other way. A notice says what the camera now says. Only the camera you right-clicked is changed, and a camera with no such switch (a panoramic or dual-lens one) says so. The entry shows a tick when that camera's rule lines are on, like Force Fit; the camera is asked (read only) when the sub-menu opens.
* **Overlay text from MQTT can feed several cameras and topics.** The window now holds a list of entries. Each entry is one
  topic going into one text overlay of one camera, with its own broker, text, unit and update time, so you can keep adding
  them: another camera, or another value (humidity in overlay 2) on the same camera. Fill in the form and press Add; pressing
  Update on the same camera and overlay number changes that entry instead of adding a second one. Each entry shows what it last
  did. "Remove from camera" takes the selected entry's text off its camera and removes it from the list; if the camera cannot be
  reached the entry stays, so the text is not forgotten there. "Forget" drops an entry without touching the camera (for a camera
  that is gone). "When KVision is closed" is one setting for all entries. Entries run on their own, so an offline camera does
  not hold up the others, a camera's overlay is never changed by two entries at once, and a refused login is still tried once
  per camera. Your existing setup becomes the first entry by itself. The window scrolls on small screens.
* **The event picture window can zoom.** Mouse wheel (around the pointer), the - and + buttons or keys, or double-click to zoom
  in on a spot and again to go back; 0 or a click on the percentage shows the whole picture. Drag to move around when zoomed
  in, up to 10 times. The target box and zone are redrawn at each zoom, so they stay on the target. Each new picture starts
  at the whole picture.
* **The event picture's snapshot button offers the full image or the zoomed view** when the picture is zoomed in, like the
  live tile and Playback do. The full image is the picture file exactly as it is (the same bytes, nothing drawn on it). The
  zoomed view is what is on screen, with the target box and zone if they are shown, saved with `_zoomed` in the name. At 100%
  there is only one choice, so it saves at once. The S key does the same.
* The event picture can no longer be dragged so that empty space shows beside it.

* **"Use another layout..." in the Backup / Restore window.** Pick any of your other layouts, or a deleted one that still has a
  backup, and give the layout you opened the window from its grid: the same size and the same merged cells. The layout keeps
  its own name, its place in the list and its toolbar setting. By default its own cameras stay where they still fit (cells
  that no longer exist, or that are now inside a merged cell, lose their camera, and the window says how many). "Bring its
  cameras too" copies the other layout's cameras instead. The layout as it was is saved first ("Before applying another
  layout"), so it can be undone from the same window.

* **Backup / Restore button next to every layout in Presets.** It opens a list of saved copies of that one layout (grid size,
  cameras and positions). "Back up now" saves a copy with an optional note. "Restore" replaces only that layout, after a
  confirmation, and first saves the layout as it is now ("Before restore"), so a restore can be undone. Recorders, settings
  and the other layouts are never touched. KVision also saves a copy of each changed layout by itself about once a day (a
  minute after it starts, then every 6 hours; empty layouts are skipped). The newest 30 copies of each layout are kept, in
  `layout-backups/` beside the settings file.
* **Deleting a layout that has backups asks what to do with them:** keep them (and bring the layout back later with the new
  "Recover a deleted layout" button in Presets) or delete them too. A layout without backups gets a last copy saved before it
  is deleted, so a mistaken trash click can be undone. Removing a recorder, which removes its layouts, saves a last copy of each.
* Every layout now has a small id of its own, saved with it. Backups are found through it, so renaming a layout or moving it in
  the list loses nothing.

* **`scripts/restore-layout.py`: put back one layout from an older copy of the settings** without touching anything else
  (`list`, `compare` and `restore`). It saves the current file first, refuses when KVision is open or when the layout in the
  copy is a different one, and checks the result.

* **The MQTT overlay text now has a "When KVision is closed" choice** (Overlay text from MQTT window): keep updating it (the
  default, done by the background detection logger), remove it from the camera, or show "--" in place of the number so an old
  value is never mistaken for a current one. The service does this within about 5 seconds of the window closing, and steps
  aside when a window is open. It needs the background service to be running.

* **Force Fit, in a tile's right-click menu.** Stretches that camera's picture to fill the whole tile, so a camera that is
  naturally 4:3 has no black bars in a 16:9 tile (the picture is slightly stretched). It is kept per camera in the settings
  (`forceFitCameras`), not in the layout, so the layout is not changed and every tile of that camera follows it.

* **The setup check warns about target size limits.** Each smart-event zone on a camera has a "Max Target Size" and a "Min Target
  Size" box on the camera's rule page, kept in the camera apart from the zone. A Max box shrunk by accident while drawing makes
  the camera ignore every person bigger than it, and nothing says so. For line crossing, intrusion, region entrance and region
  exit, the setup check now reads those boxes for each zone that has a line or area drawn and is switched on. It warns, in
  words, when a Max box is under 70% of the picture's height or width (for example "Zone 1 ignores targets taller than 14% of
  the picture"), or a Min box is over 5%. It only reads the camera. A camera that does not offer the setting is not mentioned.

* **Rule lines on the video stream can be switched on and off from Camera Tools.** A new "Rule lines on the video stream" box
  picks a camera and has Check, Turn on and Turn off. It is the camera's own switch (web page: VCA > Smart Event > General
  Settings > Metadata > Enable Stream Rule and Sub-Stream, which work as a pair), so the camera draws its line, intrusion and
  region rules on the stream, including the sub-stream the small tiles use. It reads the camera first, changes only
  `enabled` and `streamType` (the separate "Overlay Rule Frame on Background Picture" switch is written back as it was), and
  reads the camera again to confirm. A camera without the switch says so. It uses the camera's own address and saved login,
  never the recorder's, and a refused login is not tried again. Recorders set Offline are not listed.
  "Check all", "Turn on all" and "Turn off all" do the same for every camera in the list, one after the other, after a
  confirmation. Cameras that cannot take the switch are skipped and counted, and a login that one camera refused is not sent to
  another camera. A camera that answers a read but lists the setting as "notSupport" in its capabilities (the panoramic
  cameras) is counted as having no switch, not as a failure. (A recorder itself has no such switch over the network; its own screen menu button is not reachable.)
  Found by the owner: on a G3 camera this switch draws the target boxes on the video stream as well as the rule lines.

* **Choose where each camera's detection events come from.** The *Choose cameras* window (detection settings) now has a
  *Reports: camera / NVR* choice for every camera behind a recorder, and *All from camera* / *All from NVR* for a whole
  recorder. A camera can take its events from its own connection or from the recorder's, and the two can be mixed. Each camera
  is read from one place only, so nothing is logged twice. A camera with no choice of its own follows the general *Event
  source* setting. The background logger follows the same choices. Cameras that are their own recorder are not affected.
* **The detection events window says where each picture came from.** Every new log line ends with `via camera` or `via NVR`:
  the connection the report and its picture arrived on. The picture viewer's caption shows *picture from the camera* or *picture
  from the NVR*, and the picture button's tooltip says the same. The list has a new *Source* column right after the
  address (Camera, or NVR; a dash for older lines) for every entry, since a picture always comes from the device that reported the event, so the window's smallest width is a little larger. Lines written before this
  have no marker and show as before.
* **Motion that names no target can be logged and shown.** Some cameras (a panoramic camera's plain motion zone, for one) report
  that something moved but not what, because their motion detection is not a smart event. KVision kept that off the detection
  log. Two new choices in the detection settings, both off by default: write each movement to the detection log (one line when
  it starts, the next only after 10 seconds without motion, so a recorder's one-a-second repeats do not flood it), and show a
  *MOTION* frame for it on the tile.
* **Hide unlabelled motion in the detection log window.** A new tick box leaves out the motion reports that did not say what
  moved, so the list shows only labelled motion and smart events. It works with the other filters.
* **A picture for labelled motion.** Motion that names a target (human, vehicle, animal or other) is not a smart event and
  brings no picture, so KVision now asks the camera for a still when one is reported: at most one every 30 seconds for each
  camera, so a constant stream cannot fill the disk. These pictures are kept apart from the smart-event ones, with their own
  smaller limit (a quarter of *Pictures kept per camera*), and show in the detection log window like the others. Motion that
  names no target gets no picture.
* **Choose the browser KVision opens web pages in.** A new *Web browser* box in General settings picks the browser used for
  every page KVision opens: a camera's own page (right-click *Open Web UI*, the globe button on a recorder, the setup check)
  and the project's links. It lists the browsers installed here (from their launcher files) or takes a command of your own
  (`%u` is where the address goes), with a *Test* button. The chosen browser is started directly, so it is used even when
  another browser is already open; a browser that is already running just opens a new tab. Only http and https addresses are
  opened, the address is passed as one argument and never through a shell, and a browser that cannot be started falls back to
  the system default. The default is *System default*, so nothing changes until you choose.

### Changed
* **A recorder can be set "Offline" when its network is not connected.** The "Mute" box in the recorder monitoring window is now
  "Offline". Ticked, KVision makes no connection at all to that recorder's cameras: no video (its tiles say "Offline by
  choice"), no detection events, no logging (also in the background `kvision-events` service) and no status check (the
  recorder shows a grey OFFLINE badge, not an error). Unticking it connects again straight away. Recorders already muted
  keep that setting, so they are now offline as well. The terminal prints an `[Offline]` line when you change it.
* **The setup check no longer shows red for a camera that works.** A camera is red only when it cannot report detection (it
  is unreachable, the login is refused, or nothing is set up to report). When at least one kind of detection works and a single
  feature has a fault (motion with no zone drawn, for example), the card is yellow, says "Working, 1 thing(s) to look at", and
  the row says "The camera's other detection still works." Faults that stop everything stay red.
* **The background logger shows its version.** `systemctl --user status kvision-events` now has a `Status:` line such as
  `KVision 3.6.0 GIT.8134301 (x86_64) - logging, watching 24 camera(s)`, the journal's first line says the version, and
  `logs/EventLogger.status` has a `version` field. The commit in the version now follows each new commit, where it
  used to stay at the one from the last full configure.
* **The setup check can judge event pictures straight after start-up, and says what it is asking.** The row is now called
  "Camera outlines the target in its pictures" and answers "Yes." or "No." first, then says which picture it looked at. It
  used to be learned only from a live event, so it read "Not known yet" after every restart; it now also looks at the newest
  pictures already saved for the camera. A "No" explains that KVision draws its own box and zone, so it only matters when the
  pictures are looked at elsewhere. A camera whose events name no rectangle (a line crossing with only a line, for example)
  still reads "Not known yet".
* **Dates are written as "13 Nov 2026".** The Changelog screen, the Download window (the date boxes, which now take
  typing such as "9 Nov 2026"), the Playback window, the Detection events list (no leading zero on the day now), the setup
  check results, the backup list, the recorder status window and every date in the documentation use one form: day,
  three-letter English month, year. The files KVision writes for itself (the detection log, `SetupCheck.log`, picture and
  backup file names) and everything sent to or read from a recorder or camera keep their own formats.
* **A new "Camera Tools" tab in Settings.** Camera backup (with restore and the read-only camera settings window), the Setup
  check and Troubleshooting (unstick event detection) are together on one page, in that order. They moved from the NVR tab
  (backup and troubleshooting) and the Detection tab (setup check). Nothing about how they work has changed.
* **The Recorders screen lines up.** Each recorder's row now keeps the connection status and the five buttons in the same
  columns, however long its name is (a long name is cut short instead of pushing them along), and the three port boxes share
  the row evenly. The rows no longer run past the edge of the boxes around them.
* **Settings are split into sections.** The Settings page was one long column of nine boxes. It now has five tabs: *Detection*
  (the frame, where events come from, unlabelled motion, the log and pictures, and the setup check), *NVR* (status monitoring),
  *Cameras and display* (the right-click menu, on-screen badges, zoom and playback), *Audio*, and *General* (instances,
  diagnostics, the web browser, saving and media). Each section is one short page instead of a long scroll. Nothing moved out of
  Settings, and every choice saves as before.

* **Safer settings file.** KVision keeps one copy of the settings file per day (`KVision.conf.daily-YYYY-MM-DD`, the last 14
  days) as well as the `.bak` copy that is replaced at every start. A new start also waits up to 10 seconds for a previous
  window that is still shutting down, so two windows do not write the same settings file at once.

### Fixed
* **The right-click menu and its Stream Select and Quick tools sub-menus no longer run off the screen** when the camera cell is small and near an edge. They stay inside the window, and a sub-menu opens to the left when there is no room on the right. This also holds the very first time the menu is opened, when some entries only appear as it opens.
* **The camera pick-lists in Camera Tools now look like something you click.** They had the same colour as the window. They now have a lighter box, an orange drop-down arrow and an orange outline when the mouse is over them.
* **Status notices (Camera Tools, backups, background logging) are no longer hidden behind other windows.** The small message at
  the bottom of the screen used to be part of the main window, so the Settings window (where Camera Tools is) and any other
  window covered it, and you could press a button and see nothing. It is now a window of its own that stays on top, never takes
  the focus or the clicks, and goes away with the main window when that is minimized.
* The overlay text Test button now says the broker's number is in Celsius and, when Fahrenheit is chosen, shows the converted number too, for example "The broker gave -4.94 C, which is 23.11 F".
* **The on-screen detection frame now comes back by itself when a recorder returns or is set back from Offline.** A camera
  behind a recorder is found through the recorder. If the recorder was not answering at that moment, the tile gave up and
  stayed without detection until KVision was restarted. Now the tile reads the recorder's camera list in the background
  (the window never waits for it) and asks again every 20 seconds until it answers. A recorder that is set Offline is still
  not asked at all.
* A device that answered "no detection stream" (for example while it was still starting up) was never asked again. It is
  now asked once every 30 minutes, and detection starts if it answers.

* **Slow start with a network unplugged.** A tile did not know its recorder's address until after it checked whether the
  recorder was set Offline, so the first check always passed and the tile asked the unreachable recorder for the camera's
  address, which froze the window for 4 seconds per tile. A tile now reads its address first, and uses the lookup that
  remembers a failure for 30 seconds.

* **Detection events window: the controls are no longer pushed off the edge.** A long camera name in the *Only this camera*
  box, or a long notice at the bottom, used to widen the window's contents so *Refresh* and *Load 10 more* ended up past the
  right edge. Both now shorten with "..." (the notice shows in full on hover), and the window cannot be made narrower than
  its controls need.
* **The event picture viewer no longer draws its own target box on a picture the camera already framed.** A camera reports a
  target several times a second while it is still classifying it (first "Other", then "Animal"), each time with a moving
  box, and one picture file serves all of those log lines. The viewer judged the picture only by the box of the row that
  was clicked, so an "Other" row, whose box was not the one the camera drew, got extra boxes drawn on a correctly framed
  picture. It now judges the picture by every box logged for it, and draws nothing if any of them sits on the camera's
  red outline.

## [3.6.0] - 12 Nov 2026

### Added
* **Detection events window shows which entries still have video.** When the window opens, KVision asks each recorder
  (and each camera that records on its own) for its oldest recording: one small search per camera, on a background
  thread, and not repeated within ten minutes. An entry older than that gets a dimmed play button and a tooltip saying the
  recorder no longer has video from that time; double-clicking it still tries and says playback may be empty. If a camera
  cannot be asked, nothing is dimmed. Only the oldest recording is compared, not gaps in the middle.
* **Camera settings window (read only).** A new *Camera settings (read only)...* button in NVR settings opens a window that
  reads one camera's own settings on its own address: device and firmware, time and network, video streams, picture
  settings, the detection rules and what each one does on the camera, the hours of its speaker (audible alarm) and white
  light as a 7 day strip, memory card, recording and users (names only). A section a camera does not offer is left out, so
  older cameras show less. *All cameras* reads every camera one after the other into one table (model, firmware, audio and
  light hours, motion, intrusion, line crossing); hours that are not all day are shown in orange, since an NVR action only
  runs inside the camera's own hours. *Copy as text* copies one camera's settings. Nothing in it can change a camera.
  The table also names which cameras trigger each camera's speaker and light (from the recorder's event rules, with
  switched-off events marked) and has *Copy table as text*, tab separated for a spreadsheet. The Image section shows the
  *Image parameters switch* (Not Switch, Scheduled-Switch with the scene now and this month's schedule, or a PTZ's timing
  switch) and the picture values read from the right place. The detection actions are written in plain words.
* **Larger donate button in the README** (`images/donate.svg`), replacing the small badge.
* **Other events log.** An event a camera sends that KVision has no kind for (a face event, the `duration` "stayed in the
  area" report, anything new) used to be dropped without a trace. It is now written to `logs/OtherEvents.log` with the
  camera's own type name and the start of its message, so unknown events can be seen. A line is written when an event's
  state changes and at most every ten minutes while it stays the same. The camera heartbeat, `IO` (an input port changed)
  and `duration` (the follow-up to a field detection) are left out, as they say nothing new. The file is
  kept under 2 MB (one older copy). It is also written by the background logger.
* **Camera backup.** A new *Camera backup* section in NVR settings saves a camera's own configuration (its
  `/ISAPI/System/configurationData` export) to `backups/` next to the config file, with a small `.json` beside it (name,
  model, firmware, serial, date). *Back up* does the picked camera; *Back up all cameras* does every camera one after the
  other in the background, with a progress notice and a summary. Every camera is reached on its own address: a camera
  behind a recorder is found through the recorder's channel list, but the recorder itself is never backed up. A camera uses
  the recorder's login unless you give it its own username and password, which are kept for that camera once it accepts
  them. One login attempt per camera, never a blank password. A camera that does not report its details (an old doorbell)
  is skipped with a note. The files are readable only by you. The export key is built in, so there is nothing to type, and
  it must never be changed or older backups cannot be restored. *Restore* puts a chosen backup back on the camera it came
  from only: the serial number must match, a fresh backup of the camera is taken first, and nothing is sent if that fails.
  It then uploads the file, waits for the camera to restart and checks that it answers again. One camera at a time, after
  two confirmations.
* **Detection logging is separate from the on-screen frame, and can keep running after KVision is closed.** While KVision
  is open it now always logs every configured camera, whether or not a tile shows it. The global frame setting and the
  right-click *Detection frame* switch only decide what is drawn. A new *Keep logging detection events after KVision is
  closed* option in General settings controls what happens when the window closes. Turning it on installs a small systemd user service (`kvision-events.service`,
  running `kvision --headless-events`: no window, no video) that keeps the detection log and pictures going while KVision is
  closed. It steps aside while a KVision window is open (the window holds `kvision-ui.lock`), so only one of them holds a
  camera's event stream. It watches itself: dead streams are reopened, systemd restarts it if it hangs, and it writes
  `logs/EventLogger.status`, which the settings page shows as a one-line health summary. A second toolbar icon (green, or
  red and pulsing like the recorder one when the service is down, hung or a camera stream is dead) opens a menu with the
  problem and a *Restart background logging* action; while KVision is open it restarts the service by itself when it is down or hung (checked every 10 s, two bad
  readings in a row, backing off from 1 to 10 minutes if it keeps failing) and says so in a notice; opening KVision also
  restarts a service that was stopped. Off by default (with it off, nothing is logged while KVision is closed). Cameras
  that were switched off for the frame are now logged too while KVision is open.
* **Check again from the setup check window.** The window's *Refresh* button now asks the cameras again (it used to only
  re-read the saved results, so nothing seemed to happen): it checks every camera in the list. Each opened card also has
  a small *Check this camera again* button that checks only that one camera, and both wait while a check is running.
* **The setup check lists every kind of rule the camera offers.** A line crossing, intrusion, region entrance or region
  exit rule that is switched off with nothing drawn used to be left out of the card, which hid an intrusion rule that
  someone expected to be on. It is now listed in grey with a dash, "Switched off, and no line or area is drawn.", and
  is not counted as a problem. A kind the camera does not offer at all is still left out.
* **Open the camera's web page from the setup check.** Each camera's card in the detection setup check, once opened, has
  an *Open camera web page* button, the same as the tile's right-click *Open camera web UI*. For a camera behind a
  recorder it opens the camera's own address, as found by the check.
* **The statistics panel keeps its history.** The CPU, GPU and network charts used to start from zero every time the
  panel was opened, and everything collected while it was closed was thrown away. The samples (one a second, the same
  full numbers an open panel shows) are now kept in a rolling buffer, and the charts open with the whole window drawn.
* **History length.** A small button in the panel's title bar steps the kept window through 5, 15, 30 and 60 minutes;
  the choice is saved with the settings, a longer window is averaged down to the charts' slots, and closing the panel
  no longer clears it.
* **Streams and decode counters in the statistics panel.** Two new lines in the panel: the number of live FFmpeg streams
  and Hikvision SDK playback sessions that are open right now, and — added up since KVision started — the frames thrown
  away because a decoder's queue was full, and the demux or decode hiccups that were seen. The CPU line also names the
  machine's busiest core, and on NVIDIA the GPU line names the decode engine's load. All of them are part of the kept
  history too.
* **Unstick event detection button in NVR settings.** A new "Troubleshooting" section in the NVR settings panel with
  a camera picker and "Unstick event detection" button. When clicked, it toggles the \"center\" (Surveillance Center / LAN
  push) notification method off and back on for every event trigger of the selected camera or NVR channel (motion, line
  crossing, intrusion, tamper, ...), restoring the original config. This fixes
  a wedged event-detection dispatcher that accepts connections and heartbeats but delivers zero detection events.

### Fixed
* **CPU read zero.** The per-core reading reads `/proc/stat` with an until-end-of-file loop — but `/proc` files report a
  size of zero, so the loop stopped before reading a single line and the CPU chart flatlined at 0%. The file is now
  read until `readLine()` says the end; the CPU (and the busiest-core line) work again.
* **The AMD/Intel GPU reading never worked.** The same end-of-file pitfall sat in the DRM client-stats fallback, which
  reads `/proc/<pid>/fdinfo` — inherited from upstream, the loop never read a line, so a graphics card that is not
  NVIDIA always showed 0%. Such a card can now show its real load, when its driver exposes drm-engine stats.
* **Detection events filter.** "All types" now really means everything: plain labelled Motion events are included in
  that list instead of requiring their own filter choice. Choose "Motion" to see only those.

## [3.5.0] - 12 Nov 2026

### Added
* **Overlay text from MQTT.** A new *Overlay text from MQTT...* button in the settings (under the detection options) opens a
  window that shows a value from an MQTT broker, such as an outside temperature, in one of a camera's on-screen text
  overlays, and refreshes it every few minutes (5 by default). Choose the broker, port and topic (user and password if
  needed), the name of the number when the message is JSON such as `{"value": 1.5}`, the camera and which of its four text
  overlays to use, the text (for example `Outside {temp} {unit}`), Celsius or Fahrenheit, and the number of decimals. The
  value is taken as Celsius and converted when Fahrenheit is chosen. A *Test* button shows the text it would write
  without writing anything. Off by default and only runs while KVision is running. It is the one place KVision writes to
  a camera, so it is careful: it reads the camera's overlay first and changes only the text of the chosen slot (and
  switches that slot on if it was off), writes only when the text has changed, reads it back to check, tries the login
  once and stops for the session if it is refused, and never retries in a loop. The broker is read with a small built-in
  MQTT client (one connect, subscribe, first message, disconnect), so no extra package is needed. Plain MQTT without TLS
  only. Cameras behind a recorder are offered too (written through each channel's own address), and no camera is
  chosen until you pick one: Save refuses while the box is ticked without a camera. If the chosen text overlay is not in the
  camera's list (these cameras leave an unused one out), KVision adds it, which a panoramic camera accepted; an overlay that is
  switched off is switched on. The text of the chosen slot is replaced.
  A *Remove from camera* button takes the chosen text overlay off the camera again (after asking), by switching it off and
  emptying its text, which these cameras take as "delete this entry", and switches the updates off, so nobody has to log
  in to the camera to get rid of it. Tested on a DT387G2P panoramic camera with the temperature topic of a Victron system.
* **Target box and zone drawn on event pictures that have no frame.** Some cameras (a wide-angle panoramic camera has no switch for
  it) save event pictures without the red target frame, which makes it hard to see what set the camera off. Each new
  smart-event line in `Detection.log` now ends with where the camera said the target was (`box`), which zone fired
  (`zone`) and the zone's corners (`poly`). In the Detection events picture viewer, a picture that the camera did not
  frame itself gets a red box on the target and an orange outline of the zone, and the caption shows the zone number,
  for example "Intrusion (zone 1)". A picture that already has the camera's own frame is left as it is. A tick box,
  "Target and zone", hides the drawing. It applies to events logged from now on; older lines have no position.
* **Save the picture you are looking at.** The Detection events picture viewer has a camera button (or press S) that
  saves the picture on screen in the snapshot folder from the settings, in a folder for the day, named like the
  snapshots of a live tile (channel, camera, date and time) with the kind of event added, for example
  `14_NVR_Ch._14_PTZ_2026-11-11_143337_Linecrossing.jpg`. The same "Snapshot saved" box with a folder button appears.
  The time in the name is the event's time from the log.
* **Search the detection events by type.** A new type list in the Detection events window picks line crossing,
  intrusion, region entrance, region exit, tracking, motion or the other smart events, and it works together with the
  time range and the target. It replaces the "Plain motion" box: "All types" still leaves out plain motion, and choosing
  "Motion" lists it.
* **Search the detection events by time and target, across all cameras.** The Detection events window has a time range
  (last hour, 3, 12 or 24 hours, today, yesterday, last 7 days or all time), a target (human, vehicle, animal, other)
  and a "Plain motion" box, and shows how many events match, for example "124 events". The list is one list across all
  cameras, newest first, with the picture and play buttons and the picture viewer's arrows as before. Plain labelled
  motion is left out unless the box is ticked, because there are many more of those and they have no picture. The
  search reads the detection log, so it covers only the times KVision was running with detection on.
* **5-second jump buttons in playback.** A "5" rewind and a "5" forward button join the 15, 45 and 60 second ones, next
  to the play/pause button.

### Changed
* The launcher no longer prints Qt's "QML ToolTip: Binding loop detected for property implicitWidth" warning, which Qt
  gives each time a wrapped tooltip appears and which is harmless. It is still shown with `kvision --verbose`.
* **A track now keeps four snapshots, the first taken at once.** The first snapshot no longer waits a second after the
  PTZ leaves its park position, and three more follow, one a second apart. Each is named by the second it was asked
  for, so a slow reply cannot make two of them share a file. The first may show the PTZ still swinging.

### Documentation
* The README explains that the 1x1, 2x2 and similar top bar grids are temporary, are never saved, and go away when you
  click a saved layout.

## [3.4.0] - 11 Nov 2026

### Added
* **The picture viewer steps through the whole list.** Click the Picture button on any entry and the viewer opens on that
  picture; the right arrow (or the Right key) always goes to the next newest picture and the left arrow to an older one,
  skipping entries with no picture, with a counter such as "7 / 25" and each picture's own time, target and kind above
  it. A tracking entry's snapshots run oldest to newest. It covers the entries loaded in the window, so press "Load 10 more" first to
  reach older ones.
* **Playback timelines also show what the detection log holds.** The recorder saves fewer smart events than a camera
  reports (the PTZ close-up's events were mostly missing), so the timeline now adds the line, intrusion, entrance, exit
  and other events from `Detection.log` for that camera and channel. Events that only the log has are drawn as a thin
  strip in the lower half of the bar, with a note in the legend. A logged event is left out when the recorder has the
  same kind within 3 seconds. A logged event is drawn only where the bar shows video, so a recorder that records only
  on events or motion shows no tick that leads to nothing. This covers only the times KVision was running with
  detection on.
* **A PTZ that follows a target shows TRACKING on its tile.** A two-lens PTZ (close-up plus wide view) is told where to
  point by the wide lens, and the close-up itself sends no line or intrusion report while it follows. The camera does
  say when the close-up leaves its park position ("leave"), where it points about once a second, and when it is back.
  KVision now reads those messages. While the close-up follows, its tile shows an amber frame with the target the wide
  lens named, for example "HUMAN - TRACKING", and clears it when the camera is back at its park position or stops
  sending positions. No frame is shown if the wide lens named nothing in the last 15 seconds (someone steering the
  PTZ by hand), and a report the close-up makes itself is never replaced.
* **A track is logged with two snapshots a second apart.** When the PTZ starts to follow a target, the detection log gets
  a "Tracking" line (target from the wide lens, camera and recorder channel of the PTZ lens), and KVision takes two
  snapshots of the PTZ lens one and two seconds later, from the camera's own picture address with the same login. The
  Picture button on that line opens a viewer with arrows to step between them. One snapshot request at a time, and a
  refused login stops them. Not taken for cameras read through the recorder.
* **Playback timeline ticks are coloured by what the recorder says the event was.** Before, every event was red. Now
  motion is yellow, line crossing red, intrusion magenta, region entrance blue, region exit purple and any other smart
  event grey, with a small legend at the top right of the timeline showing the kinds that are drawn. The 30-minute bar
  on a live tile uses the same colours. The kind comes from the recorder's saved-event search (motion, line crossing and
  field detection are separate there). The recorder does not say who crossed, so there is no human / animal colour.

### Fixed
* **Events of different kinds in the same second keep their own pictures.** A camera can report a line crossing, a region
  entrance and an intrusion in one second, each with its own picture, but the pictures were named only by camera and
  second, so the last one overwrote the others and every log line showed the same picture. The kind is now part of the
  file name (for example `192.0.0.115_ch15_1794430690-linecrossing.jpg`). Pictures saved before still open. Two events
  of the same kind in the same second still share one picture.
* **The two lenses of a PTZ keep their event pictures apart.** Both lenses share one address, so their pictures shared
  one file name and one could overwrite the other when both fired in the same second. A two-lens camera's pictures are
  now named `<address>_ch<recorder channel>_<time>.jpg` (for example `192.0.0.115_ch14_...`). Other cameras keep their
  names, and pictures saved before still open. The per-camera limit counts each lens on its own.
* **A camera with two lenses (a PTZ with a close-up and a wide view) now logs and shows each lens as its own camera.**
  The camera names the lens in every report on its one stream (channel 1 or 2). KVision ignored that number, so the
  detection log named every event after whichever tile opened the connection first (all of them "Ch. 14 PTZ", none for
  the wide view), "Play" from the log opened the wrong lens, and both tiles flashed a frame for either lens. Now the log
  line carries the right camera name and recorder channel, and a tile shows only its own lens's reports. This covers a
  two-lens camera on its own and one behind a recorder (found on the recorder's PTZ, channels 14 and 15).

### Changed
* The right-click item and the window "Detection log" are now called **Detection events**, because the window shows more
  than the log (events, pictures and tracks). The file is still `logs/Detection.log`.

## [3.3.0] - 11 Nov 2026

### Added
* **Check detection setup (read-only).** Right-click a camera, or use the *Check now* button in the sidebar, to see
  whether it is set up to report detection events: login, address, online, firmware, smart-event metadata, motion
  zone, line and area rules (drawn but switched off, or switched on with nothing drawn) and Notify Surveillance
  Center. Results open in a window and are also written to `logs/SetupCheck.log`. An optional tick box runs the check
  at start-up (off by default). It only reads, one request at a time, and stops at the first refused login so it cannot
  lock a camera out.
* **Setup check labels are no longer cut off.** Long labels wrap, and "lives in the camera / recorder" moved into the detail text.
* **The setup check says where a rule lives.** For a camera behind a recorder it now also reads the recorder's own
  line and area rules for that channel. If the recorder has a zone of its own it adds a note, "Intrusion rule lives in
  the camera and in the recorder" (or "in the recorder only"), with the zone numbers. This explains a mystery event
  whose saved picture shows a zone the camera does not have: the recorder can run its own rule and draws it on the
  picture. Found on one recorder channel, where the recorder's intrusion zone is not in the camera.
* **Switch the detection frame on or off for all cameras in one list.** A new *Choose cameras...* button under the detection
  options opens a window with a tick box for every camera, grouped by recorder, with *All on* / *All off* for everything or
  for one recorder. It changes the same switches as the tile's right-click item, so the two always agree.
* **Event pictures are kept per camera, and how many is a setting.** The newest 100, 500 or 1000 pictures of each camera
  are kept (before, 100 in all, so one busy camera pushed out everyone else's). The choice is in the sidebar under the
  detection options; lowering it deletes the surplus at once.
* **Event pictures.** The picture a camera or recorder sends with a line or area event is kept (the newest 100, in
  `logs/pictures`; older ones are deleted). A recorder sends a link instead of the picture, and KVision downloads it
  with the recorder's login (one try; a refused login stops it). The detection log window has a new **Picture**
  column: a small button beside Play opens the picture, with the red target frame (and the rule line) when the
  camera's "Overlay Rule Frame and Target Frame on Background Picture" switch is on.
* **The setup check reports that switch.** It looks for the red outline on the rectangle an event names. The switch
  cannot be read or set over the camera's network interface, so the check only says where to find it.
* **Choose where cameras behind a recorder get their detection reports.** A new setting under User Interface Settings:
  *Each camera directly* (the default, one connection per camera) or *Through the recorder* (one connection to the
  recorder, which relays every camera's events with the channel number). A standalone camera, a dual-lens camera and a
  recorder with one or two cameras always use their own connection. Changing the setting takes effect at once.
* **Choose which reports show a frame.** Tick or untick Motion, Line crossing, Intrusion, Region entrance, Region exit
  and Other smart events, and the targets Human, Vehicle, Animal and Other. Untick Motion on a windy day and only smart
  events show. The detection log keeps every report whatever is unticked.
* On a recorder connection each report is written to the detection log under the right camera, using the channel
  number in the report, whether or not a tile shows that camera.

### Fixed
* **The frame label no longer follows plain motion right after a line or intrusion report.** For 10 seconds after a
  line, intrusion, entrance or exit report, a plain motion report (often somebody elsewhere in the picture) only
  keeps the frame alive and does not change its label. Before, a person at the desk could rename the frame of a dog
  in the intrusion zone to "HUMAN". The detection log still records every report.
* A motion report for another target no longer borrows the earlier kind name ("HUMAN - INTRUSION" when the camera
  said human motion).

* **Line crossings and intrusions from a camera's own connection were missed whenever the camera attached a picture.**
  The camera sends the picture just before the event. The code that looks for events stopped reading at the first zero
  byte in the picture, so the line or intrusion event after it was never seen, only plain motion before it. They now
  reach the detection log and the tile. Found on one camera, which sent dozens of line and intrusion events that
  KVision logged none of. Recorder connections were not affected, because a recorder sends links instead of pictures.
* **A stream that dies is reopened.** A camera that goes silent for 40 seconds (it normally sends a heartbeat every
  10) is reconnected, and a lost connection is retried with waits of 2, 4, 8, 16 and then 30 seconds for as long as a
  tile watches, where before three failures in a row stopped it for the rest of the session. A refused login still
  stops everything, so a wrong password cannot lock a camera. A device with no event stream (a doorbell) is asked
  once.


### Changed
* The frame label, border and padding shrink with the tile's height, so the label no longer crowds a small or
  medium cell. The font is 12 px on tiles about 650 pixels high or more (it was 13 px on every tile), 10 px at about 430,
  and 8 px on small tiles. It never grows beyond 12 px.

### Documentation
* `docs/TODO.md` (the to-do list, with ideas from the Node-RED Hikvision project) and
  `docs/AUDIT-2026-11-10.md` (a record of the changes made on 10 Nov 2026 and how to undo them).

## [3.2.0] - 10 Nov 2026

### Added
* **On-screen event detection.** A tile shows a coloured frame and a caption when its camera reports a target: HUMAN, VEHICLE or ANIMAL, followed by the kind of report (`MOTION`, `LINE`, `INTRUSION`, `ENTER`, `EXIT`), for example `HUMAN - LINE`. It listens to each camera's event stream (`/ISAPI/Event/notification/alertStream`), one shared connection per camera. Off by default.
* **Smart events.** Line crossing, intrusion, region entrance and region exit reports show the frame as well as labelled motion reports. Plain motion with no target type never starts a frame, but keeps a showing one alive.
* **Cameras behind an NVR.** KVision looks up each camera's own address from the NVR and listens to it with the NVR's login. These start off and are switched on one at a time.
* **Per-camera switch.** Right-click a tile and choose "Detection frame" to turn it on or off for that camera. Switching it off closes that camera's connection at once.
* **Hold time setting** (3 to 30 s) for how long the frame stays after the last report. The settings are under User Interface Settings.
* **Detection log.** Every labelled report is written to `logs/Detection.log` in the configuration folder with the camera's own time, the target, the kind of report, the camera name and address, and the recorder and channel it plays back from. A report read 10 seconds or more late ends with `received HH:mm:ss`. `logs/Frames.log` records each frame a tile showed.
* **Detection log window.** Right-click a Hikvision tile and choose "Detection log..." for the newest 10 entries, a "Load 10 more" button, a Refresh button and an "Only this camera" filter. Double-click an entry, or press its play button, to open playback 10 seconds before the event. A moment with no recording simply shows no video.

### Changed
* The routine `libva info` lines are hidden unless KVision is started with `--verbose`. A `LIBVA_MESSAGING_LEVEL` you set yourself is left alone.

### Fixed
* The frame is hidden by comparing the clock with the last report, not with one long timer: a 30 s one-shot timer was seen to fire after about 19 s.
* A tile takes the camera's login from the saved recorder list. Using the tile's own password could send a blank one, which counts as a failed login and can lock a camera. The listener also stops for the session if a camera refuses its login.

### Documentation
* The README now says that on-screen detection depends heavily on correct detection settings inside each camera, and that setting them up takes attention to detail and patience.

## [3.1.0] - 9 Nov 2026

### Added
* **Hold-to-talk two-way audio** for Hikvision cameras. A microphone badge on live tiles sends your voice (G.711 u-law, 8 kHz) to the camera speaker while held. Cameras behind an NVR are reached directly using the address the NVR reports for them.
* Talk audio follows the format each camera requests: G.711 u-law, G.711 A-law, or AAC-LC with ADTS framing (needed by some older Hikvision doorbells). Unsupported formats are refused with a clear message.
* Voice processing for small camera speakers: high-pass filter, compression and a soft limiter so peaks never clip.
* Settings: talk microphone, microphone gain (0.5x-4x), output boost (-6 to +12 dB) and an on/off switch.
* Right-click the talk badge to read and set the camera's own speaker volume.

### Documentation
* README: logo at the top and a screenshots section (the pictures come from upstream 2.x and show the original interface).

## [3.0.0] - 9 Nov 2026

First release of this independent Linux-only fork. It starts from upstream KVision 2.7.5 (Arkanista) and is no longer tracking upstream. Earlier entries below are upstream history.

### Removed
* **Windows support:** the Windows build, CI workflow, `BUILD_WINDOWS.md`, icon resources and all `_WIN32` code paths. Hikvision's own client already covers Windows.
* **Packaging recipes:** `debian/`, `packaging/arch/` and `snap/`. Run with `./kvision`.
* **Other languages:** English is the only language and the language picker is gone.

### Live view and PTZ
* Mouse-driven PTZ pad, double-digit presets, focus near/far controls with tooltips, and the preset number clears after saving.
* Drag cameras between cells (including merged Panovision cells); cursor auto-hide in windowed mode and a startup size guard.
* Right-click menu: add or replace a camera from a recorder picker, and open the camera web UI.
* Per-tile fullscreen badge toggles window fullscreen in a 1x1 grid.
* Mouse-wheel zoom inside a box-zoomed viewport (live and playback); fixed zoom selection offset and panning for scaled video.
* Third Hikvision stream with the picture aspect ratio preserved.
* Channel resolution badge, info badges hide when idle, grids up to 18x18, always-on-top Add camera window, merged-cell resize fix.
* Mouse-wheel paging through saved layouts.

### Playback
* NVR smart events on the timeline with previous/next event controls, one-frame advance and 6x speed.
* Mark a range on the timeline and download it; quick playback gets seek, event markers and frame step.
* Snapshots can save the full image or the zoomed view. **File names now use the camera/NVR time of the frame shown** (decoder frame timestamp in playback, the recorder's clock in live view), not the PC clock.
* Standalone SD-card playback falls back to the SDK search; improved fullscreen playback.

### Recorder and camera management
* Generate Grid button on recorder cards, capped tile width in the recorder cameras window.
* Thumbnails wait for a keyframe and reject corrupt or flat frames.
* Per-recorder RTSP transport, custom HTTP/RTSP ports and local camera names.

### Build
* One-command install for Debian, Ubuntu and Linux Mint: `./install.sh` installs the packages, builds KVision and adds it to the applications menu. `./install.sh --update` and `--uninstall` are included.
* Builds on Debian 10 (GCC 9, Qt 5.11); root `./kvision` launcher configures, builds and starts the app.
* FFmpeg 4.4: the RTSP timeout option is no longer passed because it enables listen mode.

## [2.7.5] - 29 Oct 2026

### EN: Features, Improvements & Bug Fixes
* **Windows System Statistics Panel (`SystemStats` / `StatsWorker`):**
  * Implemented native Win32 CPU and RAM usage monitoring in `StatsWorker::calculateCpuAndRam()` using `GetSystemTimes()`, `GetProcessTimes()`, and `K32GetProcessMemoryInfo()` (`WorkingSetSize`), fixing `0.0%` CPU and `0.0 MB` RAM readings on Windows.
  * Added Windows multi-process discovery in `StatsWorker::getProgramPids()` via `CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)` to aggregate CPU, RAM, GPU, VRAM, and Network metrics across all `kvision.exe` instances (`--auxiliary` multi-monitor windows) and child processes (`ffmpeg.exe`).
  * Added Windows GPU & VRAM monitoring via both NVIDIA `nvml.dll` (`C:\Windows\System32\nvml.dll`, including `_v2` symbol resolution and `NVML_VALUE_NOT_AVAILABLE` WDDM filtering) and universal Windows Performance Data Helper (`pdh.dll`) counters (`\GPU Engine(*)\Utilization Percentage` and `\GPU Process Memory(*)\Dedicated Usage` / `Local Usage`) supporting NVIDIA, AMD, and Intel GPUs.
  * Stabilized 1-second network speed (`Mbps`) and CPU delta sampling when opening the System Statistics panel by keeping background sampling aligned to the 1000ms timer and immediately publishing the latest cached sample via `StatsWorker::emitLatest()`.

### PL: Funkcje, Udoskonalenia i Poprawki Błędów
* **Panel statystyk systemu na Windowsie (`SystemStats` / `StatsWorker`):**
  * Dodano natywny pomiar zużycia procesora (CPU) oraz pamięci RAM w `StatsWorker::calculateCpuAndRam()` z użyciem funkcji Win32 API `GetSystemTimes()`, `GetProcessTimes()` oraz `K32GetProcessMemoryInfo()` (`WorkingSetSize`), eliminując problem stałego wyświetlania `0.0%` CPU i `0.0 MB` RAM na systemie Windows.
  * Dodano wykrywanie procesów na Windowsie w `StatsWorker::getProgramPids()` przy pomocy `CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)`, dzięki czemu statystyki CPU, RAM, GPU, VRAM oraz sieci sumują wszystkie okna `kvision.exe` (tryb wielomonitorowy `--auxiliary`) i procesy potomne (`ffmpeg.exe`).
  * Dodano odczyt obciążenia GPU i pamięci VRAM na Windowsie poprzez bibliotekę NVIDIA `nvml.dll` (`C:\Windows\System32\nvml.dll` z obsługą symboli `_v2` i filtrowaniem wartości `NVML_VALUE_NOT_AVAILABLE` na sterownikach WDDM) oraz uniwersalne liczniki systemowe Windows PDH (`pdh.dll`: `\GPU Engine(*)\Utilization Percentage` i `\GPU Process Memory(*)\Dedicated Usage` / `Local Usage`) działające na kartach NVIDIA, AMD oraz Intel.
  * Ustabilizowano 1-sekundowy takt pomiaru prędkości sieci (`Mbps`) oraz delty CPU przy otwieraniu panelu statystyk (`StatsWorker::emitLatest()`).

## [2.7.4] - 29 Oct 2026

### EN: Features, Improvements & Bug Fixes
* **Archive Video Download & Conversion Pipeline (`HikvisionDownloader`):**
  * Bundled `ffmpeg.exe` in the Windows x64 release package (`KVision-windows-x64.zip`) and added `resolveFfmpegExecutable()` so `HikvisionDownloader` automatically finds `ffmpeg.exe` next to `kvision.exe` without flashing a console window (`CREATE_NO_WINDOW`).
  * Implemented a 3-tier `.pspart` -> `.mp4` conversion pipeline: (1) `ffmpeg` CLI with video stream copy and AAC audio transcoding (`-c:v copy -c:a aac`), (2) automatic retry without audio (`-c:v copy -an`) when Hikvision PS audio streams are corrupted or unsupported, and (3) a built-in in-process `libavformat` remuxer fallback (`remuxPsToMp4InProcess`) that converts `.pspart` directly to `.mp4` without requiring an external process.
  * Fixed Windows NTFS directory entry caching during active `HCNetSDK.dll` downloads by reading uncached file sizes via file handle (`getActualFileSize()`), and added stall detection (`m_stalledTicks`) to cleanly finish SDK downloads and trigger MP4 conversion as soon as the stream ends instead of hitting an SDK timeout (`pos == 200`) and deleting `.pspart`.
  * Preserved `.pspart` files on disk if all conversion tiers ever fail so downloaded footage is never lost.
* **Windows Snapshot & Recording Folder Browsing (`SnapshotSavedDialog`, `Context`):**
  * Fixed the **"Browse"** (`Przeglądaj`) button in `SnapshotSavedDialog.qml` after taking a quick viewport snapshot by adding the missing `import CCTV_Viewer.Core 1.0` import.
  * Added `Context::openLocalFolder()` with automatic directory resolution and a native `explorer.exe` fallback on Windows across `SnapshotSavedDialog.qml`, `DownloadDialog.qml`, `PlaybackWindow.qml`, and `SideBar.qml`.
* **Windows Executable Icon & Resource Metadata (`kvision.rc`, `images/kvision.ico`):**
  * Embedded a multi-resolution (`256x256` down to `16x16`) application icon and Windows PE `VERSIONINFO` resource into `kvision.exe`.

### PL: Funkcje, Udoskonalenia i Poprawki Błędów
* **Pobieranie i konwersja nagrań z archiwum (`HikvisionDownloader`):**
  * Dołączono `ffmpeg.exe` do paczki wydania Windows x64 (`KVision-windows-x64.zip`) oraz dodano automatyczne wykrywanie `ffmpeg.exe` obok `kvision.exe` (z ukryciem okna konsoli `CREATE_NO_WINDOW`).
  * Wdrożono 3-poziomowy mechanizm konwersji `.pspart` -> `.mp4`: (1) `ffmpeg` CLI z kopiowaniem wideo i transkodowaniem dźwięku do AAC (`-c:v copy -c:a aac`), (2) automatyczne ponowienie bez ścieżki audio (`-c:v copy -an`) w przypadku uszkodzonego strumienia dźwięku z rejestratora, oraz (3) wbudowany remukser `libavformat` działający bezpośrednio w procesie aplikacji (`remuxPsToMp4InProcess`).
  * Naprawiono odczyt rzeczywistego rozmiaru pliku `.pspart` na systemie plików NTFS podczas pobierania przez `HCNetSDK.dll` oraz dodano detekcję zakończenia strumienia (`m_stalledTicks`), która natychmiast zamyka sesję pobierania i uruchamia konwersję do `.mp4` zamiast czekać na błąd timeout SDK (`pos == 200`) i usuwać plik `.pspart`.
  * Zabezpieczono plik `.pspart` przed usunięciem w razie niepowodzenia wszystkich metod konwersji.
* **Przeglądanie folderu stopklatek i nagrań na Windowsie (`SnapshotSavedDialog`, `Context`):**
  * Naprawiono niedziałający przycisk **„Przeglądaj”** po wykonaniu szybkiej stopklatki w viewporcie (`SnapshotSavedDialog.qml`) poprzez dodanie brakującego importu `import CCTV_Viewer.Core 1.0`.
  * Dodano metodę `Context::openLocalFolder()` z natywnym wsparciem `explorer.exe` na systemie Windows we wszystkich oknach programu (`SnapshotSavedDialog.qml`, `DownloadDialog.qml`, `PlaybackWindow.qml`, `SideBar.qml`).
* **Ikona programu Windows (`.exe`) i metadane wersji (`kvision.rc`, `images/kvision.ico`):**
  * Osadzono wielorozdzielczą (`256x256` – `16x16`) ikonę programu KVision oraz zasoby `VERSIONINFO` bezpośrednio w pliku wykonywalnym `kvision.exe`.

## [2.7.3] - 28 Oct 2026

### EN: Features, Improvements & Bug Fixes
* **Windows x64 Build Support & CI Workflow:** Integrated full Windows x64 compilation support (`MSVC 2022` / CMake / GitHub Actions CI, contributed by @kunxiang1 in PR #7) with automated artifact packaging (`windeployqt`, FFmpeg, Hikvision SDK, OpenSSL, and cURL DLLs) and multi-mirror HTTPS fallback for `aqtinstall`.
* **Cross-Platform Settings Import / Export:** Added a new **"Import / Export"** tab in the side panel allowing one-click export and import of the entire application configuration (`.conf` / `.ini`) between Linux and Windows, with automatic adaptation of snapshot and video recording paths to the target operating system and live hot-reload.
* **Windows Configuration File (`KVision.ini`) & Path Fixes:** Enforced `QSettings::IniFormat` on Windows so settings are stored in a standard file (`%APPDATA%\KVision\KVision.ini`) instead of the Windows Registry, and replaced fixed `.substring(7)` URL stripping with `QUrl::toLocalFile()` / `QUrl::fromLocalFile()` so Windows paths no longer start with a leading slash (`/C:/...`).
* **Unified Dark `Compact` Theme & `CheckBox` Visual Overhaul:** Fixed `CheckBox` controls on Windows where Qt's default light system palette caused black label text and oversized (`24x24`) white indicator boxes. Redesigned `Compact/CheckBox.qml` (`18x18` dark indicator, `#00f5d4` celadon accent border and vector SVG checkmark, crisp `#ffffff` label text) and configured a complete dark `[Compact\Palette]` in `qtquickcontrols2.conf` for consistent styling across Windows and Linux.

### PL: Funkcje, Udoskonalenia i Poprawki Błędów
* **Obsługa wersji Windows x64 i CI:** Wdrożono pełne wsparcie kompilacji dla systemu Windows x64 (`MSVC 2022` / CMake / GitHub Actions CI, współtworzone przez @kunxiang1 w PR #7) wraz z automatycznym pakowaniem bibliotek DLL oraz obsługą zapasowych serwerów lustrzanych HTTPS dla `aqtinstall`.
* **Wieloplatformowy Import / Eksport ustawień:** Dodano nową zakładkę **„Import / Eksport”** w panelu bocznym umożliwiającą eksport i import pełnej konfiguracji programu (`.conf` / `.ini`) pomiędzy systemami Linux i Windows wraz z automatycznym dopasowaniem ścieżek zapisu stopklatek i wideo do docelowego systemu oraz przeładowaniem na żywo.
* **Naprawa pliku konfiguracyjnego (`KVision.ini`) i ścieżek na Windowsie:** Wymuszono format `QSettings::IniFormat` na Windowsie (zapis w pliku `%APPDATA%\KVision\KVision.ini` zamiast w Rejestrze Windows) oraz wyeliminowano błędny początkowy ukośnik (`/C:/...`) w ścieżkach katalogów stopklatek i nagrań wideo poprzez użycie `QUrl::toLocalFile()` i `QUrl::fromLocalFile()`.
* **Poprawki wizualne ciemnego motywu `Compact` i pól wyboru (`CheckBox`):** Naprawiono wygląd pól wyboru (`CheckBox`) w wersji dla Windowsa, gdzie domyślna jasna paleta systemowa Qt powodowała czarny, nieczytelny tekst etykiet oraz nienaturalnie duże (`24x24`) białe kwadraty. Przeprojektowano `Compact/CheckBox.qml` (kompaktowy ciemny wskaźnik `18x18`, seledynowe obramowanie i wektorowy znacznik SVG `#00f5d4`, biały tekst `#ffffff`) oraz zdefiniowano pełną ciemną paletę `[Compact\Palette]` w `qtquickcontrols2.conf`.

## [2.7.2] - 27 Oct 2026

### EN: Features, Improvements & Bug Fixes
* **Chinese (`zh_CN`) Localization Overhaul:** Rewrote all active Simplified Chinese UI strings with proper, consistent video surveillance industry terminology (e.g., `摄像机`, `录像机/NVR`, `码流`, `主码流/子码流`, `窗格`, `回放`, `云台`) and fixed typographic conventions and format placeholders (contributed by @kunxiang1 in PR #6).
* **Ubuntu/Debian Automated Installer & Troubleshooting:** Added `tools/install_ubuntu.sh` for one-step dependency installation and compilation on Ubuntu/Debian derivatives, along with a comprehensive 5-point RTSP & QtMultimedia troubleshooting guide across all 22 localized instruction manuals.
* **Hardware Decoder Software Fallback:** Fixed an issue in `QmlAVVideoDecoder::initVideoDecoder` where a failed `av_hwdevice_ctx_create` call (e.g., unavailable GPU/VAAPI/CUDA context) aborted decoder initialization and caused a black viewport; it now gracefully falls back to CPU software decoding.
* **Hikvision Auto/Sub Stream Mode Fix:** Fixed `player.isSubStream` binding in `ViewportsLayout.qml` so `hikvision://` channels properly switch to sub-streams (`02` / `streamType: 1`) in Auto (multi-camera grid) and forced Sub modes even when `secondaryUrl` is empty.
* **Diagnostic Log Option Localization (`LNG_00549`):** Replaced the hardcoded Polish string for the diagnostic logs checkbox in `SideBar.qml` with translation key `LNG_00549` across all 22 supported languages.
* **Critical QML Load Error Logging:** Updated `customMessageHandler` in `main.cpp` to allow hard QML component errors (`is not a type`, `Cannot assign`, `is not defined`, `non-existent property`, `Unable to assign`) through to `stderr` even when diagnostic logging is disabled.
* **Explicit `AVDictionaryPtr` Deleter Type:** Replaced the generic lambda parameter `[](auto p)` with explicit `[](AVDictionary **p)` in `QmlAVOptions` (`qmlavoptions.h`) for stricter C++17 compiler compatibility.

### PL: Funkcje, Udoskonalenia i Poprawki Błędów
* **Przebudowa chińskiego tłumaczenia (`zh_CN`):** Przepisano wszystkie aktywne komunikaty interfejsu w języku chińskim uproszczonym z użyciem spójnej, profesjonalnej terminologii branży telewizji przemysłowej (CCTV) oraz poprawiono konwencje typograficzne i znaczniki formatowania (współtworzone przez @kunxiang1 w PR #6).
* **Automatyczny instalator Ubuntu/Debian i rozwiązywanie problemów:** Dodano skrypt `tools/install_ubuntu.sh` do jednoetapowej instalacji zależności i kompilacji na systemach z rodziny Ubuntu/Debian oraz rozbudowano 5-punktowy poradnik diagnostyki strumieni RTSP i wtyczek QtMultimedia we wszystkich 22 wersjach językowych instrukcji.
* **Awaryjne przełączanie dekodera sprzętowego na CPU:** Naprawiono błąd w `QmlAVVideoDecoder::initVideoDecoder`, w którym nieudana inicjalizacja urządzenia sprzętowego (`av_hwdevice_ctx_create`, np. przy braku dostępnego kontekstu VAAPI/CUDA/GPU) przerywała otwieranie dekodera i powodowała czarny ekran — teraz następuje płynne przełączenie na dekodowanie programowe (CPU).
* **Poprawa trybu Auto/Sub dla strumieni Hikvision:** Naprawiono wiązanie `player.isSubStream` w `ViewportsLayout.qml`, dzięki czemu kanały `hikvision://` poprawnie przełączają się na strumień pomocniczy (`02` / `streamType: 1`) w trybie Automatycznym (w siatce wielokamerowej) oraz wymuszonym Sub, nawet gdy pole `secondaryUrl` jest puste.
* **Lokalizacja opcji logów diagnostycznych (`LNG_00549`):** Zastąpiono zahardkodowany polski napis przy opcji pełnych logów diagnostycznych w `SideBar.qml` kluczem tłumaczenia `LNG_00549` we wszystkich 22 obsługiwanych językach.
* **Logowanie krytycznych błędów ładowania QML:** Zaktualizowano filtr `customMessageHandler` w `main.cpp`, aby przepuszczał twarde błędy kompilacji/ładowania komponentów QML (`is not a type`, `Cannot assign`, `is not defined`, `non-existent property`, `Unable to assign`) na `stderr` nawet przy wyłączonych pełnych logach diagnostycznych.
* **Jawne typowanie deletera `AVDictionaryPtr`:** Zastąpiono generyczny parametr lambdy `[](auto p)` jawnym typem `[](AVDictionary **p)` w `qmlavoptions.h` dla pełnej zgodności ze standardem C++17.

## [2.7.1-rc5] - 27 Aug 2026

### EN: Features & Bug Fixes
* **Custom Ports Live Streaming Fix:** Fixed an issue where custom HTTP/RTSP ports failed to stream video in Live View. Added dynamic reactivity in `Player.qml` to NVR settings changes, robust IP matching, and proper credential URL encoding.
* **ISAPI Discovery Architecture:** Overhauled camera channel discovery to query IP Proxy channels (`InputProxy/channels`), Analog channels (`Video/inputs/channels`), and Streaming channels (`Streaming/channels`) independently, ensuring pure IP NVRs, hybrid DVRs, and standalone IP cameras discover channels reliably.
* **Universal Authentication Negotiation:** Switched ISAPI communication to `--anyauth` in curl to automatically negotiate between Digest and Basic authentication.
* **FFmpeg Demuxer Credential Encoding:** Ensured percent-encoded credentials in RTSP URLs are preserved cleanly when loaded by QmlAV demuxer.
* **Mock Hikvision NVR Test Server:** Added `tools/mock_hikvision_server.py` supporting both ISAPI HTTP discovery and RTSP H.264 video streaming on custom ports for local development and verification.

### PL: Funkcje i Poprawki Błędów
* **Naprawa odtwarzania na niestandardowych portach:** Rozwiązano problem z brakiem obrazu na żywo przy konfiguracji niestandardowych portów HTTP/RTSP. Dodano dynamiczne odświeżanie widoków w `Player.qml` po zmianie ustawień rejestratora, ulepszono dopasowywanie adresów IP oraz dodano bezpieczne kodowanie poświadczeń w URL.
* **Usprawnienie wykrywania kanałów ISAPI:** Zreorganizowano proces wykrywania kanałów, aby niezależnie odpytywać kanały IP (`InputProxy/channels`), analogowe (`Video/inputs/channels`) oraz uniwersalne strumienie (`Streaming/channels`), gwarantując pełną zgodność z rejestratorami IP NVR, hybrydowymi DVR oraz kamerami IPC.
* **Automatyczna negocjacja autoryzacji:** Zastosowano opcję `--anyauth` w curl, co pozwala na automatyczny wybór pomiędzy Digest i Basic Authentication.
* **Kodowanie poświadczeń w demuxerze FFmpeg:** Zabezpieczono przekazywanie zakodowanych znaków w adresach RTSP bezpośrednio do demuxera QmlAV.
* **Symulator rejestratora do testów:** Dodano skrypt `tools/mock_hikvision_server.py` symulujący rejestrator Hikvision (ISAPI + RTSP H.264) na dowolnych portach do testów lokalnych.

## [2.7.1-rc4] - 7 Aug 2026

### EN: Features & Bug Fixes
* **URI Migration:** Added an automatic migration script at startup to clean up old saved `hikvision://` URIs in existing layouts, ensuring legacy saved layouts also benefit from the simplified and secure URI format (removing credentials and ports from the UI).

### PL: Funkcje i Poprawki Błędów
* **Migracja adresów URI:** Dodano automatyczny skrypt migracyjny przy starcie programu czyszczący stare zapisane adresy `hikvision://` w istniejących układach, dzięki czemu wcześniejsze układy również korzystają z uproszczonego i bezpieczniejszego formatu URI (usunięcie haseł i portów z interfejsu).

## [2.7.1-rc3] - 7 Aug 2026

### EN: Features & Bug Fixes
* **Simplified Internal URIs:** Removed credentials and port numbers from internal `hikvision://` URIs, cleaning up the configuration and improving internal URL generation logic.
* **Custom Ports Handling:** Fixed a bug where HTTP ISAPI searches would incorrectly fallback to port 80 or the SDK port instead of the configured HTTP port.

### PL: Funkcje i Poprawki Błędów
* **Uproszczenie wewnętrznych URI:** Usunięto dane logowania i numery portów z wewnętrznych adresów `hikvision://`, upraszczając konfigurację i poprawiając logikę generowania URL.
* **Obsługa niestandardowych portów:** Naprawiono błąd, przez który wyszukiwanie nagrań ISAPI HTTP niepoprawnie powracało do portu 80 lub portu SDK zamiast skonfigurowanego portu HTTP.

## [2.7.1-rc2] - 7 Aug 2026

### EN: Features & Diagnostics
* **Diagnostic Logs:** Introduced a new UI option to enable writing comprehensive diagnostic logs (including previously silenced FFmpeg and QML errors) to a dedicated `kvision_diagnostic.log` file in the application config directory. This assists in troubleshooting issues like memory leaks or silent decoding failures.

### PL: Funkcje i Diagnostyka
* **Logi diagnostyczne:** Wprowadzono nową opcję w interfejsie umożliwiającą zapis pełnych logów diagnostycznych (w tym wyciszonych wcześniej błędów FFmpeg i QML) do dedykowanego pliku `kvision_diagnostic.log` w katalogu konfiguracyjnym aplikacji. Pomaga to w diagnozowaniu problemów z wyciekami pamięci lub cichymi błędami dekodowania.

## [2.7.1-rc1] - 4 Aug 2026

### EN: Features & Bug Fixes
* **Per-NVR RTSP Transport:** Added a dedicated RTSP Transport setting (Auto/TCP/UDP) for each NVR recorder. This resolves recent connection issues over WAN/NAT by allowing users to force a specific protocol for Live View per device.
* **RTSP Transport UI Sync:** Fixed a visual bug in the viewport settings dialog and sidebar where the displayed `-rtsp_transport` FFmpeg option did not reflect the specific NVR override. The UI now accurately reads and displays the dynamically injected transport protocol.

### PL: Funkcje i Poprawki Błędów
* **Protokół RTSP per Rejestrator:** Dodano możliwość ręcznego wyboru protokołu RTSP (Auto/TCP/UDP) indywidualnie dla każdego rejestratora NVR. Rozwiązuje to ostatnie problemy z połączeniami przez WAN/NAT, umożliwiając wymuszenie protokołu dla wybranego urządzenia.
* **Synchronizacja interfejsu RTSP:** Naprawiono błąd wizualny w oknie ustawień viewportu i na pasku bocznym. Wyświetlane tam parametry FFmpeg (`-rtsp_transport`) poprawnie odzwierciedlają teraz nadpisany protokół (UDP lub TCP) przypisany do konkretnego rejestratora NVR.

## [2.7.0] - 27 Jul 2026

### EN: Features & Improvements
* **Hikvision Multi-Port Support:** Implemented independent port configuration for SDK, HTTP, and RTSP ports per NVR recorder, enabling seamless connection to recorders using non-standard or custom forwarded ports.
* **Settings UI/UX Enhancements:** Replaced implicit placeholder labels with permanent text headers above all port input fields in the NVR settings panel, ensuring context remains clear when fields are populated.
* **Multi-Language Support & Localization:** Updated all 22 supported languages with accurate localization strings for new port options.

### PL: Funkcje i Udoskonalenia
* **Obsługa wielu portów Hikvision:** Wdrożono niezależną konfigurację portów SDK, HTTP oraz RTSP dla każdego rejestratora NVR, co umożliwia prawidłowe połączenie z urządzeniami używającymi niestandardowych portów.
* **Udoskonalenia interfejsu ustawień NVR:** Zastąpiono znikające etykiety stałymi nagłówkami tekstowymi nad polami wprowadzania portów, co gwarantuje pełną czytelność po wpisaniu wartości.
* **Lokalizacja i wsparcie wielojęzyczne:** Zaktualizowano wszystkie 22 wspierane języki o przetłumaczone frazy dla opcji portów.

## [2.6.3] - 8 Jul 2026

### EN: Bug Fixes
* **Console Memory Reporting:** Enhanced the periodic memory reclaiming timer to log the exact amount of RAM (in MB) successfully returned to the operating system kernel via `malloc_trim(0)`. This message is always visible in standard console output without requiring `--verbose` mode.

### PL: Poprawki Błędów
* **Logowanie odzysku pamięci:** Ulepszono mechanizm okresowego zwalniania pamięci, dodając precyzyjną informację o dokładnej ilości pamięci RAM (w MB) pomyślnie zwróconej do jądra systemu za pomocą `malloc_trim(0)`. Komunikat ten jest zawsze widoczny na konsoli, również w trybie normalnym bez konieczności uruchamiania z flagą `--verbose`.

## [2.6.2] - 8 Jul 2026

### EN: Bug Fixes
* **Reduced Log Spam:** Suppressed repetitive QML/JS warnings, TypeErrors, and video packet decoding errors (e.g. "Unable send packet to decoder: Invalid data found...") from default output. These diagnostic logs are now only visible when running with `--verbose`.
* **Periodic Memory Reclaiming:** Added a background timer that runs once every hour to perform garbage collection and call `malloc_trim(0)`, releasing any unused heap memory back to the Linux kernel.

### PL: Poprawki Błędów
* **Ograniczenie hałasu w logach:** Wyciszono uciążliwe i powtarzające się błędy silnika QML (np. TypeError) oraz błędy dekodowania pakietów wideo ze standardowego wyjścia. Te komunikaty diagnostyczne są teraz wypisywane tylko przy uruchomieniu z parametrem `--verbose`.
* **Okresowe zwalnianie pamięci:** Dodano działający w tle zegar, który raz na godzinę wymusza odśmiecanie pamięci oraz wywołuje `malloc_trim(0)`, zwracając wszelkie nieużywane zasoby pamięci podręcznej sterty z powrotem do jądra systemu Linux.

## [2.6.1] - 7 Jul 2026

### EN: Bug Fixes
* **Fixed GPU Driver Memory Leak (NVIDIA/GLX):** Resolved a critical memory leak within the graphics driver stack (primarily affecting NVIDIA) by ensuring that the previous GLX texture image binding is explicitly released via `glXReleaseTexImageEXT` before drawing the next frame onto the X11 pixmap.
* **Thread Count Optimization:** Restricted FFmpeg decoding to a single thread per stream by default (setting `thread_count = 1` instead of `0` / auto-detect), preventing CPU thread explosion (e.g., 24 threads per camera on AMD Ryzen 9 24-core CPUs) and drastically reducing overall RAM usage and system context switching overhead.

### PL: Poprawki Błędów
* **Eliminacja wycieku pamięci w dekoderze (NVIDIA/GLX):** Naprawiono krytyczny wyciek pamięci na poziomie sterownika graficznego (szczególnie NVIDIA), powodowany brakiem zwalniania powiązania tekstury GLX (`glXReleaseTexImageEXT`) przed aktualizacją pixmapy X11 nową klatką wideo.
* **Ograniczenie liczby wątków dekodowania:** Ustawiono domyślną liczbę wątków dekodera FFmpeg na `1` dla każdego strumienia (zamiast `0` czyli auto-wykrywania), zapobiegając eksplozji wątków (np. 24 wątki na kamerę na 24-rdzeniowych procesorach AMD Ryzen 9) i drastycznie zmniejszając zużycie pamięci RAM oraz narzut przełączania kontekstu.

## [2.6.0] - 3 Jul 2026

### EN: New Features
* **Localization Expansion:** KVision is now fully localized into 20 new AI-translated languages, bringing the total number of supported languages to 22 (English, Polish, and 20 new languages). Both the entire application interface (UI) and the complete user manuals have been translated.
  * **Supported Languages:** Arabic (ar), Bulgarian (bg), Czech (cs), Danish (da), German (de), Greek (el), Spanish (es), Finnish (fi), French (fr), Hungarian (hu), Italian (it), Dutch (nl), Norwegian (no), Portuguese (pt), Romanian (ro), Slovak (sk), Swedish (sv), Turkish (tr), Ukrainian (uk), and Chinese (zh_CN).
* **Viewport Quick Playback documentation:** Added comprehensive documentation explaining the circular arrow overlay button (Miniplayer) and its detailed features in all 22 user manuals.

### PL: Nowe Funkcje
* **Rozszerzenie Lokalizacji:** KVision został w pełni przetłumaczony na 20 nowych języków wspomaganych przez AI, co daje łącznie 22 obsługiwane języki (angielski, polski oraz 20 nowych). Przetłumaczono zarówno cały interfejs aplikacji (UI), jak i pełne pliki instrukcji użytkownika.
  * **Obsługiwane języki:** arabski (ar), bułgarski (bg), czeski (cs), duński (da), niemiecki (de), grecki (el), hiszpański (es), fiński (fi), francuski (fr), węgierski (hu), włoski (it), holenderski (nl), norweski (no), portugalski (pt), rumuński (ro), słowacki (sk), szwedzki (sv), turecki (tr), ukraiński (uk) oraz chiński uproszczony (zh_CN).
* **Dokumentacja szybkiego podglądu:** Dodano szczegółowy opis nowej ikony szybkiego podglądu wstecz (Mini-odtwarzacza) oraz jej działania we wszystkich 22 plikach instrukcji użytkownika.

---

## [2.5.0] - 3 Jul 2026

### EN: New Features
* **Pan Zoom:** Added the ability to freely pan the zoomed-in video (Live, Mini-player, Archive) by holding down the middle mouse button (scroll wheel) and dragging the cursor.
* **Proportional Zoom Selection:** Introduced the `Shift` shortcut. Holding down the `Shift` key while drawing a zoom rectangle forces the selection to lock into a 16:9 aspect ratio, strictly constrained to the viewport boundaries.
* **Enforced Window Positioning:** Completely replaced the legacy window geometry saving mechanisms due to unresolvable multi-monitor projection issues in Qt. The application (both the main window and auxiliary windows) now strictly enforces launching centered on the primary monitor at 90% of its resolution, ensuring stability and predictability across all setups.
* **Localization Refactoring:** Replaced all hardcoded Polish and English strings embedded in the source code (`qsTr`, `tr`). Over 500 unique strings have been refactored into `LNG_XXXXX` identifiers, securely mapped via an improved `.ts`/`.qm` file system.
* **English-only CLI:** Command-line interface options and `--help` parameters are now permanently in English to prevent issues with delayed localization engine initialization.

### EN: Bug Fixes
* **Archive Aspect Ratio:** Fixed an issue where the aspect ratio of the video was distorted in the Archive player viewport. The `HikvisionArchivePlayer` component now correctly renders the original frame preserving its natural aspect ratio (letterboxing), instead of stretching the video to fit the UI boundaries.
* **Demuxer Memory Leaks:** Improved the object cleanup logic in the `QmlAVPlayer::stop()` routine, preventing "zombie" demuxer instances from accumulating in the background.
* **writeSetting Fix:** Added the missing implementation of the `writeSetting` method in the `Context` class, eliminating `TypeError`s and QML execution interruptions during settings migrations.

---

### PL: Nowe Funkcje
* **Przesuwanie powiększenia (Pan Zoom):** Dodano możliwość swobodnego przesuwania przybliżonego obrazu (Live, Mini-odtwarzacz, Archiwum) poprzez przytrzymanie wciśniętego środkowego przycisku myszy (kółka) i przesuwanie kursorem.
* **Proporcjonalne zaznaczanie powiększenia:** Wprowadzono skrót klawiszowy `Shift`. Trzymając wciśnięty klawisz `Shift` podczas rysowania prostokąta powiększenia (Lupka), zaznaczenie wymusza zablokowanie proporcji ekranu do 16:9, ograniczając ramkę do granic viewportu.
* **Wymuszone pozycjonowanie okien:** Zrezygnowano całkowicie z zapisywania geometrii okien po napotkaniu nieodwracalnych problemów Qt z poprawnym rzutowaniem na ekrany wielomonitorowe. Zamiast tego, aplikacja (zarówno okno główne, jak i okna pomocnicze) wymusza teraz otwieranie wyśrodkowane na głównym monitorze, w proporcjach 90% jego rozdzielczości, zapewniając stabilność i przewidywalność działania na każdym stanowisku.
* **Refaktoryzacja systemu tłumaczeń (Lokalizacja):** Zlikwidowano wszystkie sztywne polskie i angielskie teksty osadzone w kodzie źródłowym (`qsTr`, `tr`). Ponad 500 unikalnych ciągów zastąpiono jednolitymi identyfikatorami w formacie `LNG_XXXXX`, które są bezpiecznie mapowane przez ulepszony system plików `.ts`/`.qm`.
* **Wymuszony angielski w wierszu poleceń (CLI):** Opcje i parametry `--help` zostały zangielszczone na stałe, by uniknąć problemów z opóźnioną inicjalizacją mechanizmów lokalizacyjnych.

### PL: Poprawki
* **Zachowanie proporcji obrazu w Archiwum:** Naprawiono błąd zniekształcania proporcji obrazu w viewporcie odtwarzacza Archiwum. Komponent `HikvisionArchivePlayer` renderuje teraz oryginalną klatkę zachowując jej naturalny aspekt (dodając czarne paski), zamiast rozciągać wideo do wielkości okienka w interfejsie.
* **Wycieki pamięci Demuxerów:** Poprawiono logikę oczyszczania obiektów (cleanup) w procesie `QmlAVPlayer::stop()`, co zapobiega tworzeniu się "zombie" instancji demuxerów w tle.
* **Naprawa błędu writeSetting:** Dodano brakującą implementację metody `writeSetting` w klasie `Context`, co eliminuje błędy `TypeError` i przerywanie wykonywania kodu w QML przy migracjach ustawień.
