#include "secrets.h"            // Wi-Fi settings
#include <ESP8266WiFi.h>        // Library for Wi-Fi functionality
#include <ESP8266WebServer.h>   // Library to create and manage a web server
#include <FS.h>                 // Library for working with file systems (SPIFFS)


ESP8266WebServer server(80);    // Create an instance of the WebServer on port 80 (default HTTP port)


void setup() {
  Serial.begin(115200);


  // Initialize the file system (SPIFFS) on the ESP8266
  if (!SPIFFS.begin()) {        // Initialize and check success on SPIFFS
    Serial.println("Error while mounting SPIFFS");
    return;
  }

  // Connect to the Wi-Fi network using the provided SSID and password
  Serial.print("\nConnecting to " + (String)ssid);
  WiFi.mode(WIFI_STA); //Forces ardiuno to station mode
  /*
  forces the ESP8266’s radio into “station” mode, meaning it behaves like a normal
  Wi-Fi client joining an existing network, rather than possibly also running as an
  access point (WIFI_AP) or both at once (WIFI_AP_STA). Some earlier sketch or the
  chip’s saved flash settings can leave it in an unexpected mode, which can block
  a clean connection attempt.
  */
  WiFi.disconnect();
  delay(100);
  WiFi.begin(ssid, password);

  int tries = 0;
  while (WiFi.status() != WL_CONNECTED && tries < 40) {
    delay(500);
    Serial.print(".");
    tries++;
  }
  if (WiFi.status() != WL_CONNECTED) {
  Serial.println("\nFailed. Status code: " + String(WiFi.status()));
}
  Serial.println("\nIP address: " + WiFi.localIP().toString()); // Print the IP address of the ESP8266 when connected


  // Set up the web pages (URLS) and files that the server will show/use when someone visits the site
  server.serveStatic("/", SPIFFS, "/index.html");             // Serves and shows the main webpage (HTML file) when someone visits the home page
  server.serveStatic("/style.css", SPIFFS, "/style.css");     // Serve the CSS file for styling
  server.serveStatic("/script.js", SPIFFS, "/script.js");     // Serve the JavaScript file
  server.serveStatic("/favicon.ico", SPIFFS, "/favicon.png"); // Serve a favicon (small icon) for the website


  // Define custom actions/function calls for specific URLs (ie when a button press from webpage requests a particular URL)
  server.on("/forwards10", [](){ handleMove(10); });    // When requesting URL "/forwards10", call the handleMove function with parameter 10
  server.on("/forwards50", [](){ handleMove(50); });    // [](){ handleMove(x); } is a lambda function that contains the code
  server.on("/backwards10", [](){ handleMove(-10); });  // to be executed when the route is visited. These lambda functions call
  server.on("/backwards50", [](){ handleMove(-50); });  // handleMove(x) as soon as it's triggered.
  server.on("/compass", handleCompass);                 // When requesting URL "/compass", call the handleCompass function
  server.on("/speed", handleSpeed);                     // the speed box: "/speed?value=150" sends Speed:150 to the Mega
  server.on("/findnorth", [](){ handleFind("North" ); });   // the four "Find" buttons all use handleFind                                             // the four "Find" buttons all use handleFind
  server.on("/findeast", [](){ handleFind("East"); });
  server.on("/findsouth", [](){ handleFind("South"); });
  server.on("/findwest", [](){ handleFind("West"); });  
  server.on("/calibrate", handleCalibrate);              // when the "Calibrate" button is clicked, call handleCalibrate


  //  If someone tries to access a URL that does not exist (e.g. due to a typo), call the handleNotFound function
  server.onNotFound(handleNotFound);


  // Start the web server
  server.begin();
}


void loop() {
  server.handleClient();  // Listen for incoming HTTP requests and respond to them
}


// This function is called when a non-existing URL is accessed (404 error)
void handleNotFound() {
  server.send(404, "text/plain", "404: Not Found"); // Send a 404 response with a plain text message
}


// This function handles movement commands like "/forwards10" or "/backwards50"
void handleMove(int distance) {
  Serial.println("Move:" + String(distance));       // Print the movement distance to the serial monitor for Arduino Mega
  server.send(200);                                 // Send a 200 OK response to the client (browser)
}


// This function handles the compass command (like "/compass?value=30")
void handleCompass() {
  if (server.hasArg("value")) {                     // Check if there is a "value" argument in the request URL
    String valueString = server.arg("value");       // Get the "value" argument from the URL
    Serial.println("Turn:" + valueString);          // Print the compass value to the serial monitor
  }
  server.send(200);
}


// Handles the four "Find" buttons. Prints the command, such as "find:East", to the
// Serial bus: the Mega knows the compass heading and does the turning.
void handleFind( const char* direction ) {
  Serial.println("find:" + String(direction));  // Print the command for the Arduino Mega
  server.send(200);  // Send a 200 OK response to the browser
  }


// Handles the speed box (like "/speed?value=150"). The ESP only passes the value on as
// "Speed:<value>"; the web page and the Mega both check that it is in range.
void handleSpeed() {
  if (server.hasArg("value")) {                     // Check that the request has a "value" argument
    Serial.println("Speed:" + server.arg("value")); // Print the command for the Arduino Mega
    server.send(200);                               // Send a 200 OK response to the browser
  } else {
    server.send(400, "text/plain", "Missing value"); // Tell the browser something is wrong
  }
}



// Handles the "Calibrate" button. Just prints the fixed command "calibrate" to the
// Serial bus: the Mega reads the compass and stores the new offset itself.
  void handleCalibrate(){
    Serial.println("calibrate");    // Print the command for the Arduino Mega
    server.send(200);              // Send a 200 OK response to the browser
    }
