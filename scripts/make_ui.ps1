param([string]$out)
# Genere toutes les images de l'application StreetContacts (Segoe UI Variable, rendu .NET integre).
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -Filter *.png | Remove-Item
Add-Type -AssemblyName System.Drawing
$Font = "Segoe UI Variable Display"
function Rounded([float]$x,[float]$y,[float]$w,[float]$h,[float]$r){ $p=New-Object System.Drawing.Drawing2D.GraphicsPath; $d=2*$r; $p.AddArc($x,$y,$d,$d,180,90); $p.AddArc($x+$w-$d,$y,$d,$d,270,90); $p.AddArc($x+$w-$d,$y+$h-$d,$d,$d,0,90); $p.AddArc($x,$y+$h-$d,$d,$d,90,90); $p.CloseFigure(); $p }
function Canvas([int]$w,[int]$h){ $b=New-Object System.Drawing.Bitmap($w,$h,[System.Drawing.Imaging.PixelFormat]::Format32bppArgb); $g=[System.Drawing.Graphics]::FromImage($b); $g.SmoothingMode='AntiAlias'; $g.TextRenderingHint='AntiAlias'; $g.InterpolationMode='HighQualityBicubic'; $g.PixelOffsetMode='HighQuality'; ,@($b,$g) }
function Save($c,$name){ $c[1].Dispose(); $c[0].Save("$out\$name",[System.Drawing.Imaging.ImageFormat]::Png); $c[0].Dispose() }
function Col($a,$r,$g,$b){ [System.Drawing.Color]::FromArgb($a,$r,$g,$b) }
function Brush($c){ New-Object System.Drawing.SolidBrush($c) }
function F([float]$px,[string]$st="Regular"){ New-Object System.Drawing.Font($Font,$px,[System.Drawing.FontStyle]$st,[System.Drawing.GraphicsUnit]::Pixel) }
# Texte seul, image ajustee a la taille du texte (+ marge), pour un placement precis.
function TextPng($txt,$name,[float]$px,[string]$st,$color){
  $tmp=Canvas 8 8; $sz=$tmp[1].MeasureString($txt,(F $px $st),4000,[System.Drawing.StringFormat]::GenericTypographic); $tmp[1].Dispose(); $tmp[0].Dispose()
  $c=Canvas ([int][math]::Ceiling($sz.Width)+8) ([int][math]::Ceiling($px*1.32)); $c[1].DrawString($txt,(F $px $st),(Brush $color),4,0,[System.Drawing.StringFormat]::GenericTypographic); Save $c $name }

$W=1080; $H=2340   # ecran du telephone (ratio 9:19.5)
# Fond : verre sombre, coins arrondis, fin liserÃ©
$c=Canvas $W $H; $p=Rounded 2 2 ($W-4) ($H-4) 120
$c[1].FillPath((Brush (Col 246 12 12 14)),$p); $c[1].DrawPath((New-Object System.Drawing.Pen((Col 46 255 255 255),3)),$p)
$c[1].FillPath((Brush (Col 255 30 30 33)),(Rounded ([int]($W/2-70)) 30 140 12 6))   # petite barre haute
Save $c "phone.png"
# Ligne selectionnee, boutons, bulles
$c=Canvas 960 168; $c[1].FillPath((Brush (Col 255 30 30 34)),(Rounded 0 0 960 168 42)); Save $c "row.png"
$c=Canvas 960 150; $c[1].FillPath((Brush (Col 255 245 245 247)),(Rounded 0 0 960 150 75)); Save $c "btn_light.png"
$c=Canvas 960 150; $c[1].FillPath((Brush (Col 255 30 30 34)),(Rounded 0 0 960 150 75)); Save $c "btn_dark.png"
$c=Canvas 960 150; $c[1].DrawPath((New-Object System.Drawing.Pen((Col 255 245 245 247),6)),(Rounded 3 3 954 144 72)); Save $c "btn_ring.png"
$c=Canvas 960 3; $c[1].FillRectangle((Brush (Col 40 255 255 255)),0,0,960,3); Save $c "sep.png"

# Textes fixes
$white=Col 255 255 255 255; $grey=Col 255 142 142 147; $dark=Col 255 12 12 14; $red=Col 255 255 90 80
TextPng "Contacts" "t_contacts.png" 104 "Bold" $white
TextPng "Aucun contact" "t_empty.png" 58 "Bold" $white
TextPng "Prends une passante en photo, de près." "t_hint1.png" 40 "Regular" $grey
TextPng "puis appuie sur F2 pour l'enregistrer." "t_hint2.png" 40 "Regular" $grey
TextPng "Envoyer un message" "b_msg.png" 46 "Bold" $white
TextPng "Supprimer le contact" "b_del.png" 46 "Bold" $red
TextPng "Confirmer la suppression" "b_del2.png" 46 "Bold" $red
TextPng "Envoyer" "b_send.png" 46 "Bold" $dark
TextPng "Rencontrée aujourd'hui" "t_met.png" 38 "Regular" $grey
TextPng "↑ ↓    Entrée    Retour" "t_keys.png" 34 "Regular" (Col 255 90 90 96)
TextPng "Salut, c'était sympa de te rencontrer !" "m_me.png" 42 "Regular" $white
TextPng "Haha oui, moi aussi ! À bientôt." "m_her.png" 42 "Regular" $white
TextPng "Lu" "t_read.png" 32 "Regular" $grey
TextPng "Nouveau message" "t_new.png" 38 "Regular" $grey
# Bulles (dimensionnees sur le texte)
foreach($b in @(@("bub_me.png","m_me.png",(Col 255 10 132 255)),@("bub_her.png","m_her.png",(Col 255 38 38 42)))){
  $img=[System.Drawing.Image]::FromFile("$out\$($b[1])"); $bw=$img.Width+64; $bh=$img.Height+44; $img.Dispose()
  $c=Canvas $bw $bh; $c[1].FillPath((Brush $b[2]),(Rounded 0 0 $bw $bh 44)); Save $c $b[0] }

# Contacts : 12 prenoms, couleurs, numeros fictifs (555 = numero de fiction)
$names="Maya","Jade","Lina","Ines","Chloe","Sara","Nora","Lea","Zoe","Emma","Rose","Alba"
$cols=@(@(255,94,135),@(255,159,67),@(52,199,120),@(64,156,255),@(162,120,255),@(255,100,190),@(0,190,200),@(240,180,40),@(110,200,80),@(255,110,90),@(220,90,150),@(100,130,255))
for($i=0;$i -lt 12;$i++){
  $k=$cols[$i]; $c=Canvas 320 320
  $br=New-Object System.Drawing.Drawing2D.LinearGradientBrush((New-Object System.Drawing.Rectangle(0,0,320,320)),(Col 255 $k[0] $k[1] $k[2]),(Col 255 ([int]($k[0]*0.5)) ([int]($k[1]*0.5)) ([int]($k[2]*0.5))),60)
  $c[1].FillEllipse($br,2,2,316,316)
  $sf=New-Object System.Drawing.StringFormat; $sf.Alignment='Center'; $sf.LineAlignment='Center'
  $c[1].DrawString($names[$i].Substring(0,1),(F 150 "Bold"),(Brush $white),(New-Object System.Drawing.RectangleF(0,8,320,320)),$sf); Save $c ("av{0:D2}.png" -f $i)
  TextPng $names[$i] ("n{0:D2}.png" -f $i) 56 "Bold" $white            # liste
  TextPng $names[$i] ("big{0:D2}.png" -f $i) 92 "Bold" $white            # fiche
  TextPng ("+1 305-555-01{0:D2}" -f (42+$i)) ("p{0:D2}.png" -f $i) 42 "Regular" $grey
}
"{0} images" -f (Get-ChildItem $out -Filter *.png).Count

