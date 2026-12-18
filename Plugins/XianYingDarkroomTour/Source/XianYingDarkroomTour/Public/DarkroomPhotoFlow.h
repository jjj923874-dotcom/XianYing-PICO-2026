#pragma once

enum class PhotoAction { None, Hide, Drop };

struct DarkroomPhotoFlow
{
    PhotoAction Update(bool Valid, bool Aimed, bool Pinched,
        bool OtherValid = false, bool OtherAimed = false, bool OtherPinched = false)
    {
        const bool Tracked[] = { Valid, OtherValid };
        const bool Closed[] = { Pinched, OtherPinched };
        const bool Targeted[] = { Aimed, OtherAimed };
        PhotoAction Action = PhotoAction::None;
        if (Holder >= 0)
        {
            if (WasTracked[Holder] && Tracked[Holder] && WasClosed[Holder] && !Closed[Holder])
            {
                Finished = true;
                Holder = -1;
                Action = PhotoAction::Drop;
            }
        }
        else if (!Finished)
        {
            for (int Hand = 0; Hand < 2; ++Hand)
            {
                if (Tracked[Hand] && WasTracked[Hand] && !WasClosed[Hand] && Closed[Hand] && Targeted[Hand])
                {
                    Holder = Hand;
                    Action = PhotoAction::Hide;
                    break;
                }
            }
        }
        for (int Hand = 0; Hand < 2; ++Hand)
        {
            WasTracked[Hand] = Tracked[Hand];
            WasClosed[Hand] = Closed[Hand];
        }
        return Action;
    }

    int Holder = -1;
    bool Finished = false;

private:
    bool WasTracked[2] = {};
    bool WasClosed[2] = {};
};
