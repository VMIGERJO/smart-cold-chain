# Forecast

The alarm sounds when a limit is broken. The forecast tries to see that coming, at least 30 minutes ahead (CC-07). It is a small neural network that learned from the [simulated practice trips](heat-model.md). Nobody has tested it on a real trip.

## In the logger (CC-08)

Every minute the logger measures, updates the alarm, stores, sends, and only then looks ahead. The alarm reads nothing that the forecast writes.

`History` keeps the readings of the last two hours. After a restart the logger fills it again from the stored records, so the forecast continues.

`Predictor` is the interface for anything that can look ahead. Two classes implement it: `TrendPredictor` draws a straight line, and `ModelPredictor` runs the neural network.

`ForecastWarner` compares a forecast with the limits of the trip. A warning starts after three forecasts in a row outside a limit, and stops after fifteen in a row inside. The display then says WARM SOON or COLD SOON, without sound or light. Records and radio messages do not contain the warning.

## What the model sees

`MakeModelInputs` turns the history into 18 numbers. A period is a mean over some minutes: 0 to 2 minutes ago, 3 to 5, and so on, up to 90 to 120.

- The load temperature now
- For each older period, how much the load differed from now
- For each period, how much warmer the outside air was than the load

It gets no other column of the practice files, because a device does not know the weight of the load or the thickness of the walls. It also does not know whether the lid is open.

The model answers with the expected change of the load after 15, 30, 45 and 60 minutes. The program that writes the training rows calls the same function as the device, so both calculate the inputs in the same way.

## The model

Two layers of 32 neurons, with 1,796 trained numbers in 9.1 kB. LiteRT for Microcontrollers runs it in 1.4 kB of working memory (measured on a laptop). The numbers are 32-bit floats. The ESP32-S3 can calculate with those, and one forecast a minute leaves no reason to make them smaller.

The laptop tests, the demo and the board use the same version of LiteRT.

## Damage to the model

A test that changed single bytes of the model made LiteRT read outside its memory, which would stop the whole device. LiteRT expects a model that is intact. `ModelPredictor` therefore compares the SHA-256 of the model with the expected one first, and refuses it if they differ. It also refuses an answer that is not a number, or that is a change of more than 30 °C.

A model that never finishes would still stop the logger, after the reading was stored and sent. The watchdog of the chip restarts it then, after 30 seconds. `GuardedPredictor` leaves a note in memory that survives a restart, so the next start knows that the model was busy and leaves it off until the power has been away. The display says NO FORECAST. Without that note the logger would restart every minute.

## The straight line

The AI model stays in only if it does better than something simple. That is the line that best fits the load of the last 45 minutes, continued for an hour. It uses the same rules for a warning. Windows of 20, 30, 45, 60 and 90 minutes were tried on the validation trips, and 45 gave the most trips without a mistake.

## How a warning is judged

- **In time:** the warning for the right limit was on from at least 30 minutes before the breach until the breach.
- **False:** a warning that is not followed by its breach within two hours.
- Trips with a breach in the first 30 minutes are counted apart, because nothing can predict those 30 minutes ahead.

The results are in the [M6 test report](test-report-m6.md).

## Train it again

```bash
gh workflow run train --ref <branch>
gh run download --name model --dir firmware/components/cold_chain_model/src
```

GitHub trains the model with TensorFlow, in about two minutes. The same rows give the same model, byte for byte. These commands need no TensorFlow:

```bash
build/cold_chain_forecast choose            # settings, on the validation trips
build/cold_chain_forecast compare --final   # test and other-boxes
build/cold_chain_forecast compare --fresh   # 600 trips of another seed
```

## Model card

Made with reference to NATO's Principles of Responsible Use of AI.

| | |
| --- | --- |
| Purpose | Tell someone that a cool box may soon leave its limits, so that they look at it |
| Not for | Deciding whether goods can still be used, or replacing the alarm |
| Data | 600 trips from a heat model for training and 150 for choosing. All simulated |
| Limits | One kind of box and probe. Loads up to 15 kg were tested. It assumes one reading a minute |
| Known failures | Late when someone opens the lid shortly before the breach. Boxes unlike the heat model are untested |
| Human check | A person sees the warning and decides. Nothing happens automatically |
| When it fails | The display shows no warning, and the alarm at the limits works as before |
