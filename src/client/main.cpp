#include <Arduino.h>
#include <ArduinoJson.h>
#include <Servo.h>
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <ESP8266WebServer.h>

#define SERVO_PIN D1

String uuid;
String hid; // id on host

Servo servo;

ESP8266WebServer server(80);
WiFiClient client;
HTTPClient http;

bool setupCompleted = false;
bool registered = false;

String hostIP;

/* #region Setup Page */
void handlePanel() {
    server.send(200, "text/html",
    "<!DOCTYPE html>"
    "<html><head>"
    "<meta name='viewport' content='width=device-width, initial-scale=1.5'>"
    "<meta charset='UTF-8'>"
    "</head><body>"

    "<form action='/setWiFi'>"
        "<label for='ssid'>SSID:</label>"
        "<input type='text' id='ssid' name='ssid'><br>"
        "<label for='pass'>PASS:</label>"
        "<input type='password' id='pass' name='pass'><br>"
        "<label for='hip'>HOST:</label>"
        "<input type='text' id='hip' name='hip'><br>"
        "<input type='submit' value='Submit'>"
    "</body></html>"
    );
}

void setWiFi() {
    server.sendHeader("Location", "/", true);
    server.send(303, "text/plain", "");
    
    if (!server.hasArg("ssid") || !server.hasArg("hip")) return;

    String ssid = server.arg("ssid");
    String pass = server.arg("pass");
    hostIP = server.arg("hip");

    server.stop();
    WiFi.softAPdisconnect(true);

    WiFi.begin(ssid, pass);

    Serial.print("Connecting to WiFi ..");
    while (WiFi.status() != WL_CONNECTED) {
        Serial.print('.');
        delay(1000);
    }

    Serial.println("\nConnected to " + ssid);

    setupCompleted = true;
}

void setupSetup() {
    WiFi.softAP("G.N.O.M.E " + uuid);

    Serial.println("Setup page started");

    server.on("/", handlePanel);
    server.on("/setWiFi", setWiFi);
    server.begin();
}

/* #endregion */

/* #region Main Logic */
void registerClient() {
    if (http.begin(client, "http://"+hostIP+":8000/register?uuid="+uuid)) {
        int httpCode = http.GET();

        if (httpCode > 0) {

            String response = http.getString();
            Serial.println(response);
            
            if (httpCode == HTTP_CODE_OK) {
                registered = true;

                int index = response.indexOf("as C");
                hid = response.substring(index + 4);
            }
        }

        http.end();
    }
}

void handleRotation() {
    if (http.begin(client, "http://" + hostIP + ":8000/getClient?id=" + hid)) {
        int httpCode = http.GET();

        if (httpCode > 0) {
            String response = http.getString();

            StaticJsonDocument<256> doc;
            deserializeJson(doc, response);

            int target_direction = doc["target_direction"];
            int initial_direction = doc["initial_direction"];

            int direction = initial_direction - 90 + servo.read();

            if (direction >= 360) direction -= 360;
            if (direction < 0) direction += 360;

            if (target_direction != direction) {
                int delta = target_direction - (initial_direction - 90 + servo.read());
                if (delta > 180) delta -= 360;
                if (delta < -180) delta += 360;

                int dir = (delta > 0) ? 1 : -1;

                servo.write(servo.read() + dir);

                if (http.begin(client, "http://" + hostIP + ":8000/setUser")) {
                    http.addHeader("Content-Type", "application/json");

                    String payload = "{\"id\": " + hid + ", \"variable\": \"direction\", \"value\": " + direction + ", \"addition\": false}";
                    http.PUT(payload);

                    http.end();
                }
            }
        }

        http.end();
    }
}
/* #endregion */

void setup() {
    Serial.begin(9600);

    uuid = WiFi.macAddress();
    Serial.println("Client started with uuid: " + uuid);

    // Set the start angle before attach(), so the first pulse is already 90.
    // Otherwise attach() starts at the library default (1500 us, ~93 deg)
    // and the head makes an extra jump on every power-up.
    servo.write(90);
    servo.attach(SERVO_PIN, 544, 2400);

    setupSetup();
}

void loop() {
    if (setupCompleted) {
        if (!registered) {
            registerClient();
        }
        handleRotation();
        delay(0.5*1000);
    } else {
        server.handleClient();
    }
}