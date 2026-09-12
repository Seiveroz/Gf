# Compact name pools for procedural generation
FN_M = "James John Liam Noah Oliver Lucas Mateo Ethan Jack Harry George William Thomas Charlie Arthur Oscar Noah Lucas Mateo Hugo Louis Gabriel Noah Lucas Mateo Luca Marco Alessandro Diego Pablo Carlos Miguel Juan Pedro Andre Joao Luis Rafael Thiago Mohamed Ahmed Ali Omar Youssek Kylian Antoine Pierre Maxime Jonas Lukas Finn Sven Erik Magnus Anders Mikkel Christian Viktor Artem Igor Dmitri Sergei Ivan Pavel Wojciech Piotr Krzysztof Jakub Tomasz Mateusz Luka Mateo Dusan Stefan Luka Mateo Hiroshi Kenji Minho Jisoo Takumi Ryu Chen Wei Hao Jun Kai Anirudh Arjun Rohit".split()
FN_F = "Emma Olivia Ava Sophia Mia Isla Amelia Harper Lily Freya Chloe Eva Nora Ella Mia Sofia Luna Valentina Camila Isabella".split()
LN = "Smith Johnson Williams Brown Jones Miller Davis Wilson Moore Taylor Anderson Thomas Jackson White Harris Martin Thompson Garcia Martinez Robinson Clark Rodriguez Lewis Lee Walker Hall Allen Young Hernandez King Wright Lopez Hill Scott Green Adams Baker Gonzalez Nelson Carter Mitchell Perez Roberts Turner Phillips Campbell Parker Evans Edwards Collins Stewart Sanchez Morris Rogers Reed Cook Morgan Bell Murphy Bailey Rivera Cooper Richardson Cox Howard Ward Torres Peterson Gray Ramirez James Watson Brooks Kelly Sanders Price Bennett Wood Barnes Ross Henderson Coleman Jenkins Perry Powell Long Patterson Hughes Flores Washington Butler Simmons Foster Gonzales Bryant Alexander Russell Griffin Diaz Hayes Myers Ford Hamilton Graham Sullivan Wallace Woods Cole West Jordan Owens Reynolds Fisher Ellis Harrison Gibson Mcdonald Cruz Marshall Ortiz Gomez Murray Freeman Wells Webb Simpson Stevens Tucker Porter Hunter Hicks Crawford Henry Boyd Mason Dixon Hunt Holmes Washington Shaw Sinclair Campbell Ferguson MacDonald Stewart Campbell Nakamura Tanaka Yamamoto Suzuki Kim Park Choi Lee Chen Wang Li Zhang Patel Singh Kumar Silva Santos Oliveira Costa Ferreira Alves Pereira Gomez Vargas Castillo Morales Reyes Cruz Ortega Delgado".split()
NICK = "The Rocket The Magician The Wall The Falcon The Hammer El Truco The Ghost Sniper Maestro Titan Phoenix Shadow Bullet Wizard King Ace Storm Blade Phantom".split()
CITIES = "London Manchester Liverpool Birmingham Leeds Madrid Barcelona Valencia Seville Milan Rome Turin Naples Paris Lyon Marseille Munich Berlin Dortmund Hamburg Amsterdam Rotterdam Lisbon Porto Brussels Antwerp Vienna Prague Warsaw Krakow Budapest Bucharest Athens Istanbul Moscow Kyiv Stockholm Oslo Copenhagen Helsinki Dublin Edinburgh Glasgow Cardiff Zurich Geneva Oslo Tokyo Seoul Beijing Shanghai Sydney Melbourne Rio SaoPaulo BuenosAires MexicoCity NYC LA Chicago Toronto Montreal Cairo Lagos Johannesburg Casablanca Doha Dubai Riyadh".split()
NATIONS = [
    ("ENG","England","UEFA",88),("ESP","Spain","UEFA",90),("GER","Germany","UEFA",86),
    ("ITA","Italy","UEFA",85),("FRA","France","UEFA",87),("POR","Portugal","UEFA",82),
    ("NED","Netherlands","UEFA",80),("BEL","Belgium","UEFA",78),("CRO","Croatia","UEFA",76),
    ("BRA","Brazil","CONMEBOL",89),("ARG","Argentina","CONMEBOL",91),("URU","Uruguay","CONMEBOL",74),
    ("COL","Colombia","CONMEBOL",72),("CHI","Chile","CONMEBOL",68),("MEX","Mexico","CONCACAF",74),
    ("USA","United States","CONCACAF",76),("CAN","Canada","CONCACAF",70),("JPN","Japan","AFC",75),
    ("KOR","South Korea","AFC",72),("AUS","Australia","AFC",70),("KSA","Saudi Arabia","AFC",68),
    ("IRN","Iran","AFC",69),("QAT","Qatar","AFC",66),("NGA","Nigeria","CAF",73),
    ("SEN","Senegal","CAF",74),("MAR","Morocco","CAF",76),("EGY","Egypt","CAF",70),
    ("CMR","Cameroon","CAF",68),("GHA","Ghana","CAF",69),("CIV","Ivory Coast","CAF",70),
    ("RSA","South Africa","CAF",64),("NZL","New Zealand","OFC",58),("SCO","Scotland","UEFA",70),
    ("WAL","Wales","UEFA",68),("IRL","Ireland","UEFA",64),("SWE","Sweden","UEFA",70),
    ("DEN","Denmark","UEFA",74),("NOR","Norway","UEFA",72),("SUI","Switzerland","UEFA",74),
    ("AUT","Austria","UEFA",70),("POL","Poland","UEFA",72),("CZE","Czechia","UEFA",70),
    ("SRB","Serbia","UEFA",73),("UKR","Ukraine","UEFA",72),("TUR","Turkey","UEFA",72),
    ("GRE","Greece","UEFA",66),("ROU","Romania","UEFA",64),("HUN","Hungary","UEFA",64),
    ("ECU","Ecuador","CONMEBOL",70),("PER","Peru","CONMEBOL",64),("PAR","Paraguay","CONMEBOL",66),
    ("CRC","Costa Rica","CONCACAF",62),("JAM","Jamaica","CONCACAF",62),("CHI2","placeholder", "AFC",50),
]
# fix dummy
NATIONS = [n for n in NATIONS if n[0] != "CHI2"]
POS = ["GK","RB","CB","LB","RWB","LWB","CDM","CM","CAM","RM","LM","RW","LW","CF","ST"]
ROLES = ["Sweeper Keeper","Ball Playing Defender","Stopper","Full Back","Wing Back","Anchor","Box to Box","Playmaker","Mezzala","Winger","Inside Forward","Target Man","Poacher","False Nine","Shadow Striker"]
STYLES = ["Possession","Counter","Direct","Tiki Taka","Gegenpress","Park the Bus","Vertical","Wide Overlap","Low Block","High Press"]
PERSON = ["Ambitious","Loyal","Temperamental","Professional","Media Hungry","Quiet","Leader","Joker","Perfectionist","Rebel","Family First","Workhorse"]
AGENTS_N = ["CAA Stellar","Gestifute","Wasserman","ICM Stellar","Unique Sports","Base Soccer","ROOF","Universal","Key Sports","Footwork"]
COACH_STYLES = STYLES
