import type { Metadata } from "next";
import "./globals.css";

export const metadata: Metadata = {
  title: "Smart Room Guardian",
  description: "Live room monitoring and device control",
};

export default function RootLayout({
  children,
}: Readonly<{
  children: React.ReactNode;
}>) {
  return (
    <html lang="en">
      <body>{children}</body>
    </html>
  );
}
