#include <WiFi.h>
#include <Firebase.h>
#include <HardwareSerial.h>

#include <vector>

#define BUZZER_PIN  23
#define SCAN_COUNTER_LIMIT 60

using namespace std;

HardwareSerial scanner(1);
Firebase fb("https://es-attendancesystem-default-rtdb.asia-southeast1.firebasedatabase.app/");

bool start_buzzer = false;

char dayBuffer[8], timeBuffer[8], timeNotationBuffer[4], dateBuffer[16];

int systemTime = 0;
int scanCounter = SCAN_COUNTER_LIMIT;

const char* wifiSSID 			= "attendance-monitor-wifi";
const char* wifiPassword 		= "huss3x2026";
const char* timeServer 			= "pool.ntp.org";

const long gmtOffset 			= 8 * 3600;
const int  daylightOffset_sec 	= 0;

String QRInfo, day, timeStr, timeNotation, date;

vector<String> studentLists;

struct tm timeinfo;

vector<String> tokenize(String str, String delim)
{
    int start = 0, pos;
    vector<String> tokens;
	if ( delim.length() == 0 ) {
		tokens.push_back(str);
		return tokens;
	}
    while ( ( pos = str.indexOf(delim, start) ) != -1 ) {
        tokens.push_back(str.substring(start, pos));
        start = pos + delim.length();
    }
    tokens.push_back(str.substring(start));
    return tokens;
}

void setup() 
{
	Serial.begin(115200);
	delay(1000);
	WiFi.begin(wifiSSID, wifiPassword);
	Serial.print("Connecting to Wifi");
	while ( WiFi.status() != WL_CONNECTED ) {
		Serial.print(".");
		delay(1000);
	}
	Serial.println("Connected");
	configTime(gmtOffset, daylightOffset_sec, timeServer);
	Serial.print("Waiting for time");
	while ( !getLocalTime(&timeinfo) ) {
		delay(1000);
		Serial.print(".");
	}
	Serial.println("Time synced");
	pinMode(BUZZER_PIN, OUTPUT);
	scanner.begin(9600, SERIAL_8N1, 16, 17);
}

void loop()
{
	// makes sure we get the system time correct
	if ( getLocalTime(&timeinfo) )
	{
		// convert system time to string
		strftime(dayBuffer, sizeof(dayBuffer), "%A", &timeinfo);
		strftime(timeBuffer, sizeof(timeBuffer), "%I:%M", &timeinfo);
		strftime(timeNotationBuffer, sizeof(timeNotationBuffer), "%p", &timeinfo);
		strftime(dateBuffer, sizeof(dateBuffer), "%Y-%m-%d", &timeinfo);
		day = dayBuffer;
		timeStr = timeBuffer;
		timeNotation = timeNotationBuffer;
		date = dateBuffer;
		systemTime = timeStr.substring(0, timeStr.indexOf(':')).toInt() * 3600 + timeStr.substring(timeStr.indexOf(':') + 1).toInt();
		// scans through the characters inside the QR code
		while ( scanner.available() ) {
			char c = scanner.read();
			if ( c == '\r' || c == '\n' ) continue;
			QRInfo += c;
		}
		// the data is saved to the queue so that it will be processed later
		if ( !QRInfo.isEmpty() ) {
			studentLists.push_back(QRInfo);
			Serial.println("Scanned & Added to list: " + QRInfo);
			digitalWrite(BUZZER_PIN, HIGH);
			delay(1000);
			digitalWrite(BUZZER_PIN, LOW);
			QRInfo = "";
		}
		scanCounter--;
		// after the queue time, it then process the data saved in the queue list
		if ( scanCounter <= 0 ) {
			sendInformation();
			scanCounter = SCAN_COUNTER_LIMIT;
		}
	}
	delay(1000);
}

void sendInformation()
{
	String lastStudent;
	for ( String list : studentLists ) {
		// skips duplicate ;)
		if ( list == lastStudent ) continue;
		lastStudent = list;
    	// incompatible string formats are ignored ;D
		if ( !list.isEmpty() && list.indexOf(",") != 0 ) {
			list.trim();
			vector<String> token = tokenize(list, ",");
			// makes sure it has an enrolled subject code
			if ( token.size() > 3 ) {
				String subject;
				String name = token[0];
				String schoolID = token[1];
				String section  = token[2];
				name.toUpperCase();
				// makes sure school id number & section are present
				if ( schoolID && section ) {
					// iterates throught the list but ignores the name, school id number, and section
					for ( int i = 3; i < token.size(); ++i ) {
						String scheduleString;
						subject = token[i];
						subject.toUpperCase();
						// get the schedule indicated within its section & subject
						fb.getString(section + "/" + subject, scheduleString);
						// makes sure the schedule is present
						if ( !scheduleString.isEmpty() ) {
							vector<String> schedules = tokenize(scheduleString, " | ");
							// iterate through the schedule, the subject name is ignored
							for ( int j = 0; j < schedules.size() - 1; ++j ) {
								vector<String> t = tokenize(schedules[j], ",");
								int sTimeStart = ( t[1].substring(0, t[1].indexOf(':')).toInt() - 1 ) * 3600 + t[1].substring(t[1].indexOf(':') + 1).toInt();
								int sTimeEnd   = ( t[4].substring(0, t[4].indexOf(':')).toInt() + 1 ) * 3600 + t[4].substring(t[4].indexOf(':') + 1).toInt();
								// checks the system time and compares it the class schedule, it accepts the data before the class started.
								if ( ( t[6] == "42_302" || t[6] == "42_303" || t[6] == "09_303" ) && t[0].charAt(0) == day.charAt(0) ) {
									String infoStr, previousAttendanceData;
									fb.getString("zAttendance/" + date + '/' + section + '/' + subject, previousAttendanceData);
									if ( systemTime >= sTimeStart && systemTime < sTimeEnd && t[2] == timeNotation ) {
										infoStr = name + '-' + schoolID + "-Time|" + timeStr + '|' + timeNotation;
										infoStr.trim();
										if ( previousAttendanceData == "null" ) {
											fb.setString("zAttendance/" + date + '/' + section + '/' + subject, infoStr);
										} else {
											previousAttendanceData += ',' + infoStr;
											fb.setString("zAttendance/" + date + '/' + section + '/' + subject, previousAttendanceData);
										}
									}
								}
							}
						}
					}
				}
			}
		}
    }
    studentLists.clear();
}
