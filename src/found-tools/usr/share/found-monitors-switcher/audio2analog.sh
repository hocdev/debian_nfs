#!/bin/bash -e

analog_sinkid=`pacmd  list-sinks | grep index -A 1  | grep analog -B 2 | head -2 | grep index | awk -F " " '{print $NF}'`


pacmd set-default-sink $analog_sinkid

for sinput in `pacmd list-sink-inputs | grep index | awk -F " " '{print $2}'`
do
	pacmd move-sink-input $sinput $analog_sinkid
done

