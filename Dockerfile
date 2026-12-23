# Same PocketBook SDK image used by the other Sableworks device apps.
# docker build --platform linux/amd64 -t pb-folioverb-builder .
FROM pb-rsvp-builder:latest
WORKDIR /project
