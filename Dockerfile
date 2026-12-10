# Builds the Rated Layouts server (used by Railway and other Docker hosts).
FROM node:22-alpine
WORKDIR /app
COPY server/package.json server/server.js ./
ENV PORT=8787 DB_PATH=/data/rated-layouts.db
RUN mkdir -p /data
EXPOSE 8787
CMD ["node", "server.js"]
